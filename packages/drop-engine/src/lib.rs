//! C engine behind the C++/Skia Drop app.
//!
//! The whole protocol (TLS identity, HTTP server and client, web share and
//! multicast discovery) lives in the `localsend` core crate. This crate exposes
//! it through one C entry point: JSON commands go in, JSON events come out on
//! the callback. The C++ side never sees a Rust type.

use localsend::crypto::cert;
use localsend::crypto::hash::sha256_file_content;
use localsend::discovery::{
    self, DeviceChannel, DeviceIdentity, DiscoveredDevice, DiscoveryEvent, DiscoveryHandle,
    HttpChannel, Outbound, StatefulDevice,
};
use localsend::http::client::{ClientError, LsHttpClient, LsHttpClientVersion};
use localsend::http::dto::{PrepareUploadRequestDto, RegisterDto};
use localsend::http::server::common::save::FileUploadTarget;
use localsend::http::server::internal::{InternalConfig, InternalEvent};
use localsend::http::server::v2::{PrepareUploadDecisionV2, ServerEventV2};
use localsend::http::server::web::{
    WebConfig, WebDownloadConfig, WebDownloadEvent, WebI18n, WebMode, WebPages,
};
use localsend::http::server::{self, ServerConfigV2, ServerHandle, TlsConfig};
use localsend::http::state::ClientInfo;
use localsend::model::discovery::{DeviceType, ProtocolType};
use localsend::model::transfer::{FileContent, FileDto};
use localsend::multicast::{self, MulticastDevice};
use localsend::util::interface::{local_interface_addresses, InterfaceFilter};
use serde_json::{json, Value};
use std::collections::{HashMap, HashSet};
use std::ffi::{c_char, c_void, CString};
use std::sync::atomic::{AtomicU64, Ordering};
use std::sync::{Arc, Mutex};
use std::thread::JoinHandle;
use std::time::{Duration, Instant, SystemTime, UNIX_EPOCH};
use tokio::sync::{mpsc, oneshot, Mutex as AsyncMutex};
use tokio_util::sync::CancellationToken;

pub type EventCallback = extern "C" fn(*mut c_void, *const c_char);

struct UserData(*mut c_void);
unsafe impl Send for UserData {}
unsafe impl Sync for UserData {}
impl Clone for UserData {
    fn clone(&self) -> Self {
        UserData(self.0)
    }
}

#[derive(Clone)]
struct Identity {
    private_key: String,
    certificate: String,
    #[allow(dead_code)]
    certificate_hash: String,
}

#[derive(Default)]
struct ServerPending {
    decision: Mutex<Option<(String, oneshot::Sender<PrepareUploadDecisionV2>)>>,
    uploads: Mutex<HashMap<(String, String), oneshot::Sender<FileUploadTarget>>>,
    download_decisions: Mutex<HashMap<String, oneshot::Sender<bool>>>,
    downloads: Mutex<HashMap<(String, String), oneshot::Sender<FileContent>>>,
}

struct ServerState {
    handle: ServerHandle,
    stop_tx: Option<oneshot::Sender<()>>,
}

struct DiscoveryState {
    handle: Arc<DiscoveryHandle>,
    stop_tx: Option<oneshot::Sender<()>>,
    listener: tokio::task::JoinHandle<()>,
    device: MulticastDevice,
    protocol: ProtocolType,
    port: u16,
    filter: InterfaceFilter,
}

struct Shared {
    identity: Mutex<Option<Identity>>,
    server: AsyncMutex<Option<ServerState>>,
    server_pending: AsyncMutex<Arc<ServerPending>>,
    discovery: AsyncMutex<Option<DiscoveryState>>,
    cancel_tokens: Mutex<HashMap<String, CancellationToken>>,
}

#[derive(Clone)]
struct Ctx {
    cb: EventCallback,
    user: UserData,
    shared: Arc<Shared>,
}

impl Ctx {
    fn emit(&self, event: Value) {
        let text = event.to_string();
        let text = text.replace('\0', "");
        if let Ok(cstr) = CString::new(text) {
            (self.cb)(self.user.0, cstr.as_ptr());
        }
    }

    fn emit_error(&self, event: &str, request_id: Option<&str>, kind: &str, message: &str) {
        let mut value = json!({"event": event, "kind": kind, "message": message});
        if let Some(id) = request_id {
            value["request_id"] = json!(id);
        }
        self.emit(value);
    }
}

fn now_millis(time: SystemTime) -> u64 {
    time.duration_since(UNIX_EPOCH)
        .map(|d| d.as_millis() as u64)
        .unwrap_or(0)
}

fn protocol_from_str(value: &str) -> ProtocolType {
    if value == "https" {
        ProtocolType::Https
    } else {
        ProtocolType::Http
    }
}

fn protocol_str(value: &ProtocolType) -> &'static str {
    match value {
        ProtocolType::Http => "http",
        ProtocolType::Https => "https",
    }
}

fn device_type_from_str(value: &str) -> Option<DeviceType> {
    match value.to_lowercase().as_str() {
        "mobile" => Some(DeviceType::Mobile),
        "desktop" => Some(DeviceType::Desktop),
        "web" => Some(DeviceType::Web),
        "headless" => Some(DeviceType::Headless),
        "server" => Some(DeviceType::Server),
        _ => None,
    }
}

fn device_type_str(value: &Option<DeviceType>) -> Option<&'static str> {
    value.as_ref().map(|t| match t {
        DeviceType::Mobile => "mobile",
        DeviceType::Desktop => "desktop",
        DeviceType::Web => "web",
        DeviceType::Headless => "headless",
        DeviceType::Server => "server",
    })
}

fn opt_string(value: &Value, key: &str) -> Option<String> {
    value.get(key).and_then(|v| v.as_str()).map(|s| s.to_string())
}

fn str_or(value: &Value, key: &str, fallback: &str) -> String {
    opt_string(value, key).unwrap_or_else(|| fallback.to_string())
}

fn client_error_fields(error: &ClientError) -> (&'static str, Option<u16>, String) {
    match error {
        ClientError::StatusCode(e) => ("status", Some(e.status), e.message.clone().unwrap_or_default()),
        ClientError::Reqwest(e) => ("reqwest", None, e.to_string()),
        ClientError::Json(e) => ("json", None, e.to_string()),
        ClientError::Io(e) => ("io", None, e.to_string()),
        ClientError::Other(e) => ("other", None, format!("{e:#}")),
        ClientError::Cancelled => ("cancelled", None, "Request canceled".to_string()),
    }
}

fn emit_client_error(ctx: &Ctx, event: &str, request_id: &str, error: &ClientError) {
    let (kind, status, message) = client_error_fields(error);
    let mut value = json!({
        "event": event,
        "request_id": request_id,
        "kind": kind,
        "message": message,
    });
    if let Some(status) = status {
        value["status"] = json!(status);
    }
    ctx.emit(value);
}

fn new_client(
    identity: &Identity,
    expected_fingerprint: Option<String>,
    timeout_ms: Option<u64>,
) -> Result<LsHttpClient, ClientError> {
    LsHttpClient::new(
        &identity.private_key,
        &identity.certificate,
        LsHttpClientVersion::V2,
        expected_fingerprint,
        timeout_ms.map(Duration::from_millis),
    )
}

// ---------------------------------------------------------------------------
// Server
// ---------------------------------------------------------------------------

async fn stop_server(ctx: &Ctx) -> bool {
    let taken = ctx.shared.server.lock().await.take();
    if let Some(mut state) = taken {
        if let Some(stop_tx) = state.stop_tx.take() {
            let _ = stop_tx.send(());
        }
        state.handle.wait_stopped().await;
        true
    } else {
        false
    }
}

async fn run_server(ctx: Ctx, cmd: Value) {
    stop_server(&ctx).await;

    let port = cmd.get("port").and_then(|v| v.as_u64()).unwrap_or(53317) as u16;
    let alias = str_or(&cmd, "alias", "Drop");
    let version = str_or(&cmd, "version", "2.2");
    let fingerprint = str_or(&cmd, "fingerprint", "");
    let pin = opt_string(&cmd, "pin").filter(|p| !p.is_empty());
    let verify_checksums = cmd
        .get("verify_checksums")
        .and_then(|v| v.as_bool())
        .unwrap_or(true);
    let device_model = opt_string(&cmd, "device_model");
    let device_type = opt_string(&cmd, "device_type").and_then(|d| device_type_from_str(&d));

    let tls = match cmd.get("tls") {
        Some(Value::Object(map)) => Some(TlsConfig {
            cert: map.get("cert").and_then(|v| v.as_str()).unwrap_or("").to_string(),
            private_key: map
                .get("private_key")
                .and_then(|v| v.as_str())
                .unwrap_or("")
                .to_string(),
        }),
        _ => None,
    };

    let (v2_tx, v2_rx) = mpsc::channel::<ServerEventV2>(32);

    let (web_rx, web_mode) = match cmd.get("web").and_then(|w| w.get("mode")).and_then(|m| m.as_str()) {
        Some("download") => {
            let (tx, rx) = mpsc::channel::<WebDownloadEvent>(32);
            let mut files: HashMap<String, FileDto> = HashMap::new();
            if let Some(map) = cmd.get("web").and_then(|w| w.get("files")).and_then(|f| f.as_object()) {
                for (key, value) in map {
                    if let Ok(file) = serde_json::from_value::<FileDto>(value.clone()) {
                        files.insert(key.clone(), file);
                    }
                }
            }
            let pin = opt_string(cmd.get("web").unwrap(), "pin").filter(|p| !p.is_empty());
            (
                Some(rx),
                WebMode::Download(WebDownloadConfig {
                    files,
                    pin,
                    event_tx: tx,
                }),
            )
        }
        Some("upload") => (None, WebMode::Upload),
        _ => (None, WebMode::Disabled),
    };

    let i18n = match cmd.get("web").and_then(|w| w.get("i18n")).and_then(|v| v.as_object()) {
        Some(map) => {
            let defaults = WebI18n::default();
            let get = |key: &str, fallback: String| {
                map.get(key)
                    .and_then(|v| v.as_str())
                    .map(|s| s.to_string())
                    .unwrap_or(fallback)
            };
            WebI18n {
                waiting: get("waiting", defaults.waiting),
                enter_pin: get("enterPin", defaults.enter_pin),
                invalid_pin: get("invalidPin", defaults.invalid_pin),
                too_many_attempts: get("tooManyAttempts", defaults.too_many_attempts),
                rejected: get("rejected", defaults.rejected),
                upload_rejected: get("uploadRejected", defaults.upload_rejected),
                busy: get("busy", defaults.busy),
                files: get("files", defaults.files),
                file_name: get("fileName", defaults.file_name),
                size: get("size", defaults.size),
                drop_hint: get("dropHint", defaults.drop_hint),
            }
        }
        None => WebI18n::default(),
    };

    let web_config = WebConfig {
        mode: web_mode,
        i18n,
        pages: WebPages::default(),
    };

    let (internal_config, internal_rx) = match opt_string(&cmd, "show_token").filter(|t| !t.is_empty()) {
        Some(show_token) => {
            let (tx, rx) = mpsc::channel::<InternalEvent>(16);
            (
                Some(InternalConfig {
                    show_token,
                    event_tx: tx,
                }),
                Some(rx),
            )
        }
        None => (None, None),
    };

    let (stop_tx, stop_rx) = oneshot::channel::<()>();

    let handle = match server::start_with_port(
        port,
        tls,
        ClientInfo {
            alias,
            version,
            device_model,
            device_type,
            token: fingerprint,
        },
        internal_config,
        Some(ServerConfigV2 {
            pin,
            verify_checksums,
            event_tx: v2_tx,
        }),
        web_config,
        stop_rx,
    )
    .await
    {
        Ok(handle) => handle,
        Err(error) => {
            ctx.emit(json!({"event": "server_start_failed", "error": format!("{error:#}")}));
            return;
        }
    };

    let bound_port = handle.port();
    let addresses: Vec<String> = handle
        .local_addresses()
        .iter()
        .map(|address| address.to_string())
        .collect();

    let pending = Arc::new(ServerPending::default());
    {
        let mut server = ctx.shared.server.lock().await;
        *server = Some(ServerState {
            handle,
            stop_tx: Some(stop_tx),
        });
        *ctx.shared.server_pending.lock().await = pending.clone();
    }

    ctx.emit(json!({
        "event": "server_started",
        "port": bound_port,
        "addresses": addresses,
    }));

    let listener_ctx = ctx.clone();
    tokio::spawn(async move {
        server_listen(listener_ctx, pending, v2_rx, web_rx, internal_rx).await;
    });
}

async fn recv_opt<T>(rx: &mut Option<mpsc::Receiver<T>>) -> Option<T> {
    match rx {
        Some(rx) => rx.recv().await,
        None => std::future::pending::<Option<T>>().await,
    }
}

async fn server_listen(
    ctx: Ctx,
    pending: Arc<ServerPending>,
    mut v2_rx: mpsc::Receiver<ServerEventV2>,
    mut web_rx: Option<mpsc::Receiver<WebDownloadEvent>>,
    mut internal_rx: Option<mpsc::Receiver<InternalEvent>>,
) {
    let mut v2_open = true;
    loop {
        if !v2_open && web_rx.is_none() && internal_rx.is_none() {
            break;
        }
        tokio::select! {
            event = v2_rx.recv(), if v2_open => {
                match event {
                    Some(event) => handle_v2_event(&ctx, &pending, event),
                    None => v2_open = false,
                }
            }
            event = recv_opt(&mut web_rx) => {
                match event {
                    Some(event) => handle_web_event(&ctx, &pending, event),
                    None => web_rx = None,
                }
            }
            event = recv_opt(&mut internal_rx) => {
                match event {
                    Some(InternalEvent::Show { args }) => {
                        ctx.emit(json!({"event": "show", "args": args}));
                    }
                    None => internal_rx = None,
                }
            }
        }
    }
}

fn handle_v2_event(ctx: &Ctx, pending: &Arc<ServerPending>, event: ServerEventV2) {
    match event {
        ServerEventV2::Register { ip, info } => {
            ctx.emit(json!({"event": "register", "ip": ip.to_string(), "info": info}));
        }
        ServerEventV2::PrepareUpload {
            session_id,
            ip,
            info,
            sender_fingerprint,
            files,
            decision_tx,
        } => {
            *pending.decision.lock().unwrap() = Some((session_id.clone(), decision_tx));
            ctx.emit(json!({
                "event": "prepare_upload",
                "session_id": session_id,
                "ip": ip.to_string(),
                "info": info,
                "sender_fingerprint": sender_fingerprint,
                "files": files,
            }));
        }
        ServerEventV2::FileUpload {
            session_id,
            file_id,
            file,
            target_tx,
        } => {
            pending
                .uploads
                .lock()
                .unwrap()
                .insert((session_id.clone(), file_id.clone()), target_tx);
            ctx.emit(json!({
                "event": "file_upload",
                "session_id": session_id,
                "file_id": file_id,
                "file": file,
            }));
        }
        ServerEventV2::SessionEnd { session_id, reason } => {
            pending
                .uploads
                .lock()
                .unwrap()
                .retain(|(sid, _), _| sid != &session_id);
            let reason_str = match reason {
                localsend::http::server::v2::SessionEndReasonV2::Finished => "finished",
                localsend::http::server::v2::SessionEndReasonV2::Cancelled => "cancelled",
            };
            ctx.emit(json!({
                "event": "session_end",
                "session_id": session_id,
                "reason": reason_str,
            }));
        }
        ServerEventV2::PrepareUploadAborted { session_id } => {
            {
                let mut slot = pending.decision.lock().unwrap();
                if slot.as_ref().is_some_and(|(sid, _)| sid == &session_id) {
                    *slot = None;
                }
            }
            ctx.emit(json!({
                "event": "prepare_upload_aborted",
                "session_id": session_id,
            }));
        }
        ServerEventV2::CancelReceived { ip, session_id } => {
            ctx.emit(json!({
                "event": "cancel_received",
                "ip": ip.to_string(),
                "session_id": session_id,
            }));
        }
        ServerEventV2::ListenerFailed { error } => {
            ctx.emit(json!({"event": "listener_failed", "error": error}));
        }
    }
}

fn handle_web_event(ctx: &Ctx, pending: &Arc<ServerPending>, event: WebDownloadEvent) {
    match event {
        WebDownloadEvent::PrepareDownload {
            ip,
            session_id,
            user_agent,
            decision_tx,
        } => {
            pending
                .download_decisions
                .lock()
                .unwrap()
                .insert(session_id.clone(), decision_tx);
            ctx.emit(json!({
                "event": "web_prepare_download",
                "ip": ip.to_string(),
                "session_id": session_id,
                "user_agent": user_agent,
            }));
        }
        WebDownloadEvent::FileDownload {
            session_id,
            file_id,
            file,
            content_tx,
        } => {
            pending
                .downloads
                .lock()
                .unwrap()
                .insert((session_id.clone(), file_id.clone()), content_tx);
            ctx.emit(json!({
                "event": "web_file_download",
                "session_id": session_id,
                "file_id": file_id,
                "file": file,
            }));
        }
    }
}

async fn respond_prepare_upload(ctx: &Ctx, cmd: Value) {
    let pending = ctx.shared.server_pending.lock().await.clone();
    let Some((_sid, decision_tx)) = pending.decision.lock().unwrap().take() else {
        return;
    };
    let decision = match cmd.get("accept") {
        Some(Value::Array(ids)) => PrepareUploadDecisionV2::Accept(
            ids.iter()
                .filter_map(|id| id.as_str().map(|s| s.to_string()))
                .collect::<HashSet<_>>(),
        ),
        Some(Value::Null) | None => PrepareUploadDecisionV2::Decline,
        _ => PrepareUploadDecisionV2::Decline,
    };
    let _ = decision_tx.send(decision);
}

async fn respond_file_upload(ctx: Ctx, cmd: Value) {
    let session_id = str_or(&cmd, "session_id", "");
    let file_id = str_or(&cmd, "file_id", "");
    let path = str_or(&cmd, "path", "");
    let file_size = cmd.get("file_size").and_then(|v| v.as_u64()).unwrap_or(0);

    let pending = ctx.shared.server_pending.lock().await.clone();
    let target_tx = pending
        .uploads
        .lock()
        .unwrap()
        .remove(&(session_id.clone(), file_id.clone()));

    let Some(target_tx) = target_tx else {
        ctx.emit(json!({
            "event": "file_upload_result",
            "session_id": session_id,
            "file_id": file_id,
            "path": path,
            "error": "No pending file upload for this file",
        }));
        return;
    };

    let (progress_tx, mut progress_rx) = mpsc::channel::<u64>(16);
    {
        let ctx = ctx.clone();
        let session_id = session_id.clone();
        let file_id = file_id.clone();
        tokio::spawn(async move {
            let mut last_emit: Option<Instant> = None;
            while let Some(written) = progress_rx.recv().await {
                let now = Instant::now();
                let is_final = written >= file_size;
                if !is_final {
                    if let Some(last) = last_emit {
                        if now.duration_since(last) < Duration::from_millis(20) {
                            continue;
                        }
                    }
                }
                last_emit = Some(now);
                let progress = if file_size == 0 {
                    1.0
                } else {
                    (written as f64 / file_size as f64).min(1.0)
                };
                ctx.emit(json!({
                    "event": "file_upload_progress",
                    "session_id": session_id,
                    "file_id": file_id,
                    "progress": progress,
                }));
            }
        });
    }

    let (result_tx, result_rx) = oneshot::channel::<Result<(), String>>();
    let target = FileUploadTarget::Path {
        path: path.clone().into(),
        result_tx,
        progress_tx: Some(progress_tx),
    };
    if target_tx.send(target).is_err() {
        ctx.emit(json!({
            "event": "file_upload_result",
            "session_id": session_id,
            "file_id": file_id,
            "path": path,
            "error": "Upload request already ended",
        }));
        return;
    }

    match result_rx.await {
        Ok(Ok(())) => {
            ctx.emit(json!({
                "event": "file_upload_result",
                "session_id": session_id,
                "file_id": file_id,
                "path": path,
                "error": null,
            }));
        }
        Ok(Err(error)) => {
            ctx.emit(json!({
                "event": "file_upload_result",
                "session_id": session_id,
                "file_id": file_id,
                "path": path,
                "error": error,
            }));
        }
        Err(_) => {
            ctx.emit(json!({
                "event": "file_upload_result",
                "session_id": session_id,
                "file_id": file_id,
                "path": path,
                "error": "Upload request aborted",
            }));
        }
    }
}

async fn fail_file_upload(ctx: &Ctx, cmd: Value) {
    let session_id = str_or(&cmd, "session_id", "");
    let file_id = str_or(&cmd, "file_id", "");
    let pending = ctx.shared.server_pending.lock().await.clone();
    pending
        .uploads
        .lock()
        .unwrap()
        .remove(&(session_id, file_id));
}

async fn cancel_server_session(ctx: &Ctx, cmd: Value) {
    let session_id = str_or(&cmd, "session_id", "");
    let pending = ctx.shared.server_pending.lock().await.clone();
    {
        let server = ctx.shared.server.lock().await;
        if let Some(state) = server.as_ref() {
            state.handle.cancel_v2_session(&session_id).await;
        }
    }
    pending
        .uploads
        .lock()
        .unwrap()
        .retain(|(sid, _), _| sid != &session_id);
}

async fn respond_prepare_download(ctx: &Ctx, cmd: Value) {
    let session_id = str_or(&cmd, "session_id", "");
    let accept = cmd.get("accept").and_then(|v| v.as_bool()).unwrap_or(false);
    let pending = ctx.shared.server_pending.lock().await.clone();
    let decision = pending.download_decisions.lock().unwrap().remove(&session_id);
    if let Some(tx) = decision {
        let _ = tx.send(accept);
    }
}

async fn respond_file_download(ctx: &Ctx, cmd: Value) {
    let session_id = str_or(&cmd, "session_id", "");
    let file_id = str_or(&cmd, "file_id", "");
    let path = str_or(&cmd, "path", "");
    let pending = ctx.shared.server_pending.lock().await.clone();
    let content = pending
        .downloads
        .lock()
        .unwrap()
        .remove(&(session_id, file_id));
    if let Some(tx) = content {
        let _ = tx.send(FileContent::Path(path.into()));
    }
}

async fn fail_file_download(ctx: &Ctx, cmd: Value) {
    let session_id = str_or(&cmd, "session_id", "");
    let file_id = str_or(&cmd, "file_id", "");
    let pending = ctx.shared.server_pending.lock().await.clone();
    pending.downloads.lock().unwrap().remove(&(session_id, file_id));
}

// ---------------------------------------------------------------------------
// Discovery
// ---------------------------------------------------------------------------

fn stored_device_json(stored: &StatefulDevice) -> Value {
    let channels: Vec<Value> = stored
        .get_ranked_channels()
        .iter()
        .filter_map(|channel| channel.http())
        .map(|http| {
            let state = stored.channels.get(&DeviceChannel::Http(http.clone()));
            let outbound = match state.map(|s| s.outbound) {
                Some(Outbound::Reachable(_)) => "reachable",
                Some(Outbound::Failed(_)) => "failed",
                _ => "untested",
            };
            let inbound = state.and_then(|s| s.inbound).map(now_millis);
            json!({
                "host": http.host,
                "port": http.port,
                "protocol": protocol_str(&http.protocol),
                "outbound": outbound,
                "inbound_at_millis": inbound,
            })
        })
        .collect();
    json!({
        "alias": stored.device.alias,
        "version": stored.device.version,
        "device_model": stored.device.device_model,
        "device_type": device_type_str(&stored.device.device_type),
        "fingerprint": stored.device.fingerprint,
        "download": stored.device.download,
        "channels": channels,
    })
}

async fn stop_discovery(ctx: &Ctx) -> bool {
    let taken = ctx.shared.discovery.lock().await.take();
    if let Some(mut state) = taken {
        if let Some(stop_tx) = state.stop_tx.take() {
            let _ = stop_tx.send(());
        }
        state.listener.abort();
        state.handle.wait_stopped().await;
        true
    } else {
        false
    }
}

async fn run_start_discovery(ctx: Ctx, cmd: Value) {
    stop_discovery(&ctx).await;

    let alias = str_or(&cmd, "alias", "Drop");
    let version = str_or(&cmd, "version", "2.2");
    let fingerprint = str_or(&cmd, "fingerprint", "");
    let device_model = opt_string(&cmd, "device_model");
    let device_type = opt_string(&cmd, "device_type").and_then(|d| device_type_from_str(&d));
    let port = cmd.get("port").and_then(|v| v.as_u64()).unwrap_or(53317) as u16;
    let protocol = protocol_from_str(&str_or(&cmd, "protocol", "http"));
    let download = cmd.get("download").and_then(|v| v.as_bool()).unwrap_or(false);
    let cert_pem = str_or(&cmd, "cert_pem", "");
    let private_key_pem = str_or(&cmd, "private_key_pem", "");
    let timeout_ms = cmd.get("timeout_ms").and_then(|v| v.as_u64()).unwrap_or(2000);
    let answer = cmd.get("answer").and_then(|v| v.as_bool()).unwrap_or(true);

    let parse_list = |key: &str| -> Option<Vec<String>> {
        cmd.get(key).and_then(|v| v.as_array()).map(|items| {
            items
                .iter()
                .filter_map(|i| i.as_str().map(|s| s.to_string()))
                .collect()
        })
    };
    let filter = InterfaceFilter {
        whitelist: parse_list("whitelist"),
        blacklist: parse_list("blacklist"),
    };

    let device = MulticastDevice {
        alias,
        version,
        device_model,
        device_type,
        fingerprint,
        port,
        protocol,
        download,
    };

    let (event_tx, mut event_rx) = mpsc::channel::<DiscoveryEvent>(64);
    let (stop_tx, stop_rx) = oneshot::channel::<()>();

    // A custom multicast address replaces the IPv4 group and turns off the
    // fixed IPv6 group, as the old app did.
    let custom_group = cmd
        .get("multicast_group")
        .and_then(|v| v.as_str())
        .and_then(|s| s.parse::<std::net::Ipv4Addr>().ok());
    let handle = discovery::start(
        discovery::DiscoveryConfig {
            group: custom_group.unwrap_or(multicast::DEFAULT_MULTICAST_GROUP),
            group_v6: if custom_group.is_some() {
                None
            } else {
                Some(multicast::DEFAULT_MULTICAST_GROUP_V6)
            },
            port: multicast::DEFAULT_PORT,
            interface_filter: filter.clone(),
            device: device.clone(),
            identity: DeviceIdentity {
                cert_pem,
                private_key_pem,
            },
            timeout: Duration::from_millis(timeout_ms),
            event_tx: Some(event_tx),
        },
        stop_rx,
    )
    .await;
    handle.set_answer_announcements(answer);
    let multicast_error = handle.multicast_error().map(|e| format!("{e:#}"));
    let handle = Arc::new(handle);

    let listener_ctx = ctx.clone();
    let listener_handle = handle.clone();
    let listener = tokio::spawn(async move {
        while let Some(event) = event_rx.recv().await {
            match event {
                DiscoveryEvent::Discovered { device } | DiscoveryEvent::Updated { device } => {
                    if let Some(stored) = listener_handle.device_by_fingerprint(&device.fingerprint) {
                        listener_ctx.emit(json!({
                            "event": "discovery_device",
                            "device": stored_device_json(&stored),
                        }));
                    }
                }
                DiscoveryEvent::Unreachable { device, error } => {
                    if let Some(stored) = listener_handle
                        .unconfirmed_devices()
                        .into_iter()
                        .find(|stored| stored.device.fingerprint == device.fingerprint)
                    {
                        listener_ctx.emit(json!({
                            "event": "discovery_unreachable",
                            "device": stored_device_json(&stored),
                            "error": error,
                        }));
                    }
                }
                DiscoveryEvent::MulticastFailed => {
                    listener_ctx.emit(json!({"event": "discovery_multicast_failed"}));
                }
            }
        }
    });

    {
        let mut discovery = ctx.shared.discovery.lock().await;
        *discovery = Some(DiscoveryState {
            handle,
            stop_tx: Some(stop_tx),
            listener,
            device,
            protocol,
            port,
            filter,
        });
    }

    ctx.emit(json!({
        "event": "discovery_started",
        "multicast_error": multicast_error,
    }));
}

async fn run_announce(ctx: &Ctx) {
    let handle = ctx.shared.discovery.lock().await.as_ref().map(|d| d.handle.clone());
    if let Some(handle) = handle {
        handle.announce().await;
    }
}

async fn run_discover(ctx: &Ctx, cmd: Value) {
    let data = {
        let discovery = ctx.shared.discovery.lock().await;
        discovery.as_ref().map(|d| {
            (
                d.handle.clone(),
                d.filter.clone(),
                d.port,
                d.protocol,
            )
        })
    };
    let Some((handle, filter, port, protocol)) = data else {
        return;
    };
    let known: Vec<HttpChannel> = cmd
        .get("known")
        .and_then(|v| v.as_array())
        .map(|items| {
            items
                .iter()
                .filter_map(|item| {
                    Some(HttpChannel {
                        host: opt_string(item, "host")?,
                        port: item.get("port")?.as_u64()? as u16,
                        protocol: protocol_from_str(&opt_string(item, "protocol").unwrap_or_else(|| "http".into())),
                    })
                })
                .collect()
        })
        .unwrap_or_default();
    let grace_ms = cmd.get("grace_ms").and_then(|v| v.as_u64()).unwrap_or(1200);
    let interface_ips = local_interface_addresses(&filter).unwrap_or_default();
    let result = handle
        .discover_staged(known, interface_ips, port, protocol, Duration::from_millis(grace_ms))
        .await;
    ctx.emit(json!({
        "event": "discover_finished",
        "error": result.err().map(|e| format!("{e:#}")),
    }));
}

async fn run_scan_subnet(ctx: &Ctx, cmd: Value) {
    let data = {
        let discovery = ctx.shared.discovery.lock().await;
        discovery.as_ref().map(|d| (d.handle.clone(), d.port, d.protocol))
    };
    let Some((handle, port, protocol)) = data else {
        return;
    };
    let interface_ip = str_or(&cmd, "interface_ip", "");
    let Ok(ip) = interface_ip.parse() else {
        return;
    };
    let result = handle.scan_subnet(ip, port, protocol).await;
    ctx.emit(json!({
        "event": "scan_finished",
        "interface_ip": interface_ip,
        "error": result.err().map(|e| format!("{e:#}")),
    }));
}

async fn run_observe_inbound(ctx: &Ctx, cmd: Value) {
    let handle = ctx.shared.discovery.lock().await.as_ref().map(|d| d.handle.clone());
    let Some(handle) = handle else {
        return;
    };
    let Some(device) = cmd.get("device") else {
        return;
    };
    let discovered = DiscoveredDevice {
        alias: str_or(device, "alias", ""),
        version: str_or(device, "version", "2.2"),
        device_model: opt_string(device, "device_model"),
        device_type: opt_string(device, "device_type").and_then(|d| device_type_from_str(&d)),
        fingerprint: str_or(device, "fingerprint", ""),
        channel: DeviceChannel::Http(HttpChannel {
            host: str_or(device, "host", ""),
            port: device.get("port").and_then(|v| v.as_u64()).unwrap_or(53317) as u16,
            protocol: protocol_from_str(&str_or(device, "protocol", "http")),
        }),
        download: device.get("download").and_then(|v| v.as_bool()).unwrap_or(false),
    };
    handle.observe_inbound(discovered).await;
}

async fn run_report_outbound(ctx: &Ctx, cmd: Value) {
    let handle = ctx.shared.discovery.lock().await.as_ref().map(|d| d.handle.clone());
    let Some(handle) = handle else {
        return;
    };
    let Some(channel) = cmd.get("channel") else {
        return;
    };
    let fingerprint = str_or(&cmd, "fingerprint", "");
    let error = opt_string(&cmd, "error");
    handle.report_outbound(
        &fingerprint,
        DeviceChannel::Http(HttpChannel {
            host: str_or(channel, "host", ""),
            port: channel.get("port").and_then(|v| v.as_u64()).unwrap_or(53317) as u16,
            protocol: protocol_from_str(&str_or(channel, "protocol", "http")),
        }),
        match error {
            Some(error) => Err(error),
            None => Ok(()),
        },
    );
}

// ---------------------------------------------------------------------------
// HTTP client and hashing
// ---------------------------------------------------------------------------

fn register_dto_from_json(info: &Value) -> RegisterDto {
    RegisterDto {
        alias: str_or(info, "alias", "Drop"),
        version: str_or(info, "version", "2.2"),
        device_model: opt_string(info, "deviceModel").or_else(|| opt_string(info, "device_model")),
        device_type: opt_string(info, "deviceType")
            .or_else(|| opt_string(info, "device_type"))
            .and_then(|d| device_type_from_str(&d)),
        token: str_or(info, "token", ""),
        port: info.get("port").and_then(|v| v.as_u64()).unwrap_or(53317) as u16,
        protocol: protocol_from_str(&str_or(info, "protocol", "http")),
        has_web_interface: info
            .get("hasWebInterface")
            .or_else(|| info.get("has_web_interface"))
            .and_then(|v| v.as_bool())
            .unwrap_or(false),
    }
}

async fn run_prepare_upload(ctx: Ctx, cmd: Value) {
    let request_id = str_or(&cmd, "request_id", "");
    let identity = ctx.shared.identity.lock().unwrap().clone();
    let Some(identity) = identity else {
        ctx.emit_error("prepare_upload_error", Some(&request_id), "other", "No device identity");
        return;
    };
    let protocol = protocol_from_str(&str_or(&cmd, "protocol", "http"));
    let host = str_or(&cmd, "host", "");
    let port = cmd.get("port").and_then(|v| v.as_u64()).unwrap_or(53317) as u16;
    let pin = opt_string(&cmd, "pin").filter(|p| !p.is_empty());
    let expected_fingerprint = opt_string(&cmd, "expected_fingerprint").filter(|f| !f.is_empty());
    let timeout_ms = cmd.get("timeout_ms").and_then(|v| v.as_u64());

    let client = match new_client(&identity, expected_fingerprint, timeout_ms) {
        Ok(client) => client,
        Err(error) => {
            emit_client_error(&ctx, "prepare_upload_error", &request_id, &error);
            return;
        }
    };

    let payload_json = cmd.get("payload").cloned().unwrap_or(Value::Null);
    let info = payload_json.get("info");
    let mut files = HashMap::new();
    if let Some(map) = payload_json.get("files").and_then(|f| f.as_object()) {
        for (id, value) in map {
            match serde_json::from_value::<FileDto>(value.clone()) {
                Ok(file) => {
                    files.insert(id.clone(), file);
                }
                Err(error) => {
                    ctx.emit_error(
                        "prepare_upload_error",
                        Some(&request_id),
                        "other",
                        &format!("Invalid file payload: {error}"),
                    );
                    return;
                }
            }
        }
    }
    let payload = PrepareUploadRequestDto {
        info: register_dto_from_json(info.unwrap_or(&Value::Null)),
        files,
    };

    let token = CancellationToken::new();
    ctx.shared
        .cancel_tokens
        .lock()
        .unwrap()
        .insert(request_id.clone(), token.clone());

    let result = client
        .prepare_upload(protocol, &host, port, None, payload, pin.as_deref(), token)
        .await;

    ctx.shared.cancel_tokens.lock().unwrap().remove(&request_id);

    match result {
        Ok(response) => {
            let mut event = json!({
                "event": "prepare_upload_result",
                "request_id": request_id,
                "status_code": response.status_code,
            });
            if let Some(body) = response.response {
                event["session_id"] = json!(body.session_id);
                event["files"] = json!(body.files);
            }
            ctx.emit(event);
        }
        Err(error) => emit_client_error(&ctx, "prepare_upload_error", &request_id, &error),
    }
}

async fn run_upload_file(ctx: Ctx, cmd: Value) {
    let request_id = str_or(&cmd, "request_id", "");
    let identity = ctx.shared.identity.lock().unwrap().clone();
    let Some(identity) = identity else {
        ctx.emit_error("upload_failed", Some(&request_id), "other", "No device identity");
        return;
    };
    let protocol = protocol_from_str(&str_or(&cmd, "protocol", "http"));
    let host = str_or(&cmd, "host", "");
    let port = cmd.get("port").and_then(|v| v.as_u64()).unwrap_or(53317) as u16;
    let expected_fingerprint = opt_string(&cmd, "expected_fingerprint").filter(|f| !f.is_empty());
    let public_key = opt_string(&cmd, "public_key");
    let session_id = str_or(&cmd, "session_id", "");
    let file_id = str_or(&cmd, "file_id", "");
    let auth_token = str_or(&cmd, "token", "");
    let path = str_or(&cmd, "path", "");
    let file_size = cmd.get("file_size").and_then(|v| v.as_u64()).unwrap_or(0);

    let client = match new_client(&identity, expected_fingerprint, None) {
        Ok(client) => client,
        Err(error) => {
            emit_client_error(&ctx, "upload_failed", &request_id, &error);
            return;
        }
    };

    let cancel = CancellationToken::new();
    ctx.shared
        .cancel_tokens
        .lock()
        .unwrap()
        .insert(request_id.clone(), cancel.clone());

    let last_emit = AtomicU64::new(0);
    let progress_ctx = ctx.clone();
    let progress_request = request_id.clone();
    let progress = move |sent: u64| {
        let now = Instant::now();
        let is_final = sent >= file_size;
        let previous = last_emit.load(Ordering::Relaxed);
        // Store milliseconds since an arbitrary start; throttle non-final updates to 20 ms.
        let now_ms = static_start_millis(now);
        if !is_final && previous != 0 && now_ms.saturating_sub(previous) < 20 {
            return;
        }
        last_emit.store(now_ms, Ordering::Relaxed);
        let progress = if file_size == 0 {
            1.0
        } else {
            (sent as f64 / file_size as f64).min(1.0)
        };
        progress_ctx.emit(json!({
            "event": "upload_progress",
            "request_id": progress_request,
            "progress": progress,
        }));
    };

    let result = client
        .upload(
            protocol,
            &host,
            port,
            public_key,
            &session_id,
            &file_id,
            &auth_token,
            FileContent::Path(path.into()),
            progress,
            cancel,
        )
        .await;

    ctx.shared.cancel_tokens.lock().unwrap().remove(&request_id);

    match result {
        Ok(()) => {
            ctx.emit(json!({
                "event": "upload_finished",
                "request_id": request_id,
            }));
        }
        Err(error) => emit_client_error(&ctx, "upload_failed", &request_id, &error),
    }
}

fn static_start_millis(_now: Instant) -> u64 {
    use std::sync::OnceLock;
    static START: OnceLock<Instant> = OnceLock::new();
    let start = START.get_or_init(Instant::now);
    start.elapsed().as_millis() as u64 + 1
}

async fn run_cancel_remote(ctx: &Ctx, cmd: Value) {
    let identity = ctx.shared.identity.lock().unwrap().clone();
    let Some(identity) = identity else {
        return;
    };
    let protocol = protocol_from_str(&str_or(&cmd, "protocol", "http"));
    let host = str_or(&cmd, "host", "");
    let port = cmd.get("port").and_then(|v| v.as_u64()).unwrap_or(53317) as u16;
    let session_id = str_or(&cmd, "session_id", "");
    let expected_fingerprint = opt_string(&cmd, "expected_fingerprint").filter(|f| !f.is_empty());
    let client = match new_client(&identity, expected_fingerprint, Some(5000)) {
        Ok(client) => client,
        Err(error) => {
            emit_client_error(ctx, "cancel_remote_result", &session_id, &error);
            return;
        }
    };
    let result = client.cancel(protocol, &host, port, &session_id).await;
    match result {
        Ok(()) => ctx.emit(json!({"event": "cancel_remote_result", "session_id": session_id, "ok": true})),
        Err(error) => {
            let (kind, _, message) = client_error_fields(&error);
            ctx.emit(json!({
                "event": "cancel_remote_result",
                "session_id": session_id,
                "ok": false,
                "kind": kind,
                "message": message,
            }));
        }
    }
}

async fn run_hash_file(ctx: Ctx, cmd: Value) {
    let request_id = str_or(&cmd, "request_id", "");
    let path = str_or(&cmd, "path", "");
    let cancel = CancellationToken::new();
    ctx.shared
        .cancel_tokens
        .lock()
        .unwrap()
        .insert(request_id.clone(), cancel.clone());

    let last_emit = AtomicU64::new(0);
    let progress_ctx = ctx.clone();
    let progress_request = request_id.clone();
    let result = sha256_file_content(FileContent::Path(path.into()), &cancel, move |bytes| {
        let now_ms = static_start_millis(Instant::now());
        let previous = last_emit.load(Ordering::Relaxed);
        if previous != 0 && now_ms.saturating_sub(previous) < 20 {
            return;
        }
        last_emit.store(now_ms, Ordering::Relaxed);
        progress_ctx.emit(json!({
            "event": "hash_progress",
            "request_id": progress_request,
            "bytes": bytes,
        }));
    })
    .await;

    ctx.shared.cancel_tokens.lock().unwrap().remove(&request_id);

    match result {
        Ok(hash) => ctx.emit(json!({
            "event": "hash_done",
            "request_id": request_id,
            "hash": hash,
        })),
        Err(error) => {
            let (kind, message) = match error {
                localsend::crypto::hash::HashError::Cancelled => ("cancelled", "Hashing has been cancelled".to_string()),
                localsend::crypto::hash::HashError::Io(io) => ("io", io.to_string()),
            };
            ctx.emit(json!({
                "event": "hash_failed",
                "request_id": request_id,
                "kind": kind,
                "message": message,
            }));
        }
    }
}

// ---------------------------------------------------------------------------
// Command dispatch and C ABI
// ---------------------------------------------------------------------------

async fn handle_command(ctx: Ctx, text: String) {
    handle_command_inner(ctx, text).await;
}

async fn handle_command_inner(ctx: Ctx, text: String) {
    let command: Value = match serde_json::from_str(&text) {
        Ok(value) => value,
        Err(error) => {
            ctx.emit(json!({"event": "engine_error", "message": format!("Invalid command JSON: {error}")}));
            return;
        }
    };
    let name = command.get("command").and_then(|v| v.as_str()).unwrap_or("");
    match name {
        "set_identity" => {
            let identity = Identity {
                private_key: str_or(&command, "private_key", ""),
                certificate: str_or(&command, "certificate", ""),
                certificate_hash: str_or(&command, "certificate_hash", ""),
            };
            *ctx.shared.identity.lock().unwrap() = Some(identity);
        }
        "generate_security_context" => {
            let request_id = opt_string(&command, "request_id");
            let result = tokio::task::spawn_blocking(cert::generate_self_signed).await;
            match result {
                Ok(Ok(cert)) => {
                    let mut event = json!({
                        "event": "security_context",
                        "private_key": cert.private_key_pem,
                        "public_key": cert.public_key_pem,
                        "certificate": cert.certificate_pem,
                        "certificate_hash": cert.fingerprint,
                    });
                    if let Some(id) = request_id {
                        event["request_id"] = json!(id);
                    }
                    ctx.emit(event);
                }
                Ok(Err(error)) => {
                    ctx.emit_error("security_context_failed", request_id.as_deref(), "other", &format!("{error:#}"));
                }
                Err(error) => {
                    ctx.emit_error("security_context_failed", request_id.as_deref(), "other", &error.to_string());
                }
            }
        }
        "start_server" => run_server(ctx, command).await,
        "stop_server" => {
            stop_server(&ctx).await;
            ctx.emit(json!({"event": "server_stopped"}));
        }
        "respond_prepare_upload" => respond_prepare_upload(&ctx, command).await,
        "respond_file_upload" => respond_file_upload(ctx, command).await,
        "fail_file_upload" => fail_file_upload(&ctx, command).await,
        "cancel_session" => cancel_server_session(&ctx, command).await,
        "respond_prepare_download" => respond_prepare_download(&ctx, command).await,
        "respond_file_download" => respond_file_download(&ctx, command).await,
        "fail_file_download" => fail_file_download(&ctx, command).await,
        "start_discovery" => run_start_discovery(ctx, command).await,
        "stop_discovery" => {
            stop_discovery(&ctx).await;
            ctx.emit(json!({"event": "discovery_stopped"}));
        }
        "discover" => run_discover(&ctx, command).await,
        "announce" => run_announce(&ctx).await,
        "scan_subnet" => run_scan_subnet(&ctx, command).await,
        "observe_inbound" => run_observe_inbound(&ctx, command).await,
        "report_outbound" => run_report_outbound(&ctx, command).await,
        "set_answer_announcements" => {
            let answer = command.get("answer").and_then(|v| v.as_bool()).unwrap_or(true);
            let handle = ctx.shared.discovery.lock().await.as_ref().map(|d| d.handle.clone());
            if let Some(handle) = handle {
                handle.set_answer_announcements(answer);
            }
        }
        "prepare_upload" => run_prepare_upload(ctx, command).await,
        "upload_file" => run_upload_file(ctx, command).await,
        "cancel_remote" => run_cancel_remote(&ctx, command).await,
        "cancel_request" => {
            let request_id = str_or(&command, "request_id", "");
            if let Some(token) = ctx.shared.cancel_tokens.lock().unwrap().remove(&request_id) {
                token.cancel();
            }
        }
        "hash_file" => run_hash_file(ctx, command).await,
        "shutdown" => {
            stop_server(&ctx).await;
            stop_discovery(&ctx).await;
            ctx.emit(json!({"event": "shutdown_done"}));
        }
        other => {
            ctx.emit(json!({"event": "engine_error", "message": format!("Unknown command: {other}")}));
        }
    }
}

#[repr(C)]
pub struct DropEngine {
    tx: Option<mpsc::UnboundedSender<String>>,
    join: Option<JoinHandle<()>>,
}

#[no_mangle]
pub extern "C" fn drop_engine_new(cb: EventCallback, user: *mut c_void) -> *mut DropEngine {
    let _ = tracing_subscriber::fmt()
        .with_writer(std::io::stderr)
        .with_ansi(false)
        .try_init();

    let (tx, mut rx) = mpsc::unbounded_channel::<String>();
    let ctx = Ctx {
        cb,
        user: UserData(user),
        shared: Arc::new(Shared {
            identity: Mutex::new(None),
            server: AsyncMutex::new(None),
            server_pending: AsyncMutex::new(Arc::new(ServerPending::default())),
            discovery: AsyncMutex::new(None),
            cancel_tokens: Mutex::new(HashMap::new()),
        }),
    };

    let join = std::thread::Builder::new()
        .name("drop-engine".into())
        .spawn(move || {
            let runtime = match tokio::runtime::Builder::new_multi_thread()
                .enable_all()
                .thread_name("drop-engine-worker")
                .build()
            {
                Ok(runtime) => runtime,
                Err(error) => {
                    ctx.emit(json!({"event": "engine_error", "message": format!("Runtime failed: {error}")}));
                    return;
                }
            };
            runtime.block_on(async move {
                while let Some(text) = rx.recv().await {
                    let ctx = ctx.clone();
                    tokio::spawn(async move {
                        handle_command(ctx, text).await;
                    });
                }
            });
        })
        .ok();

    Box::into_raw(Box::new(DropEngine {
        tx: Some(tx),
        join,
    }))
}

#[no_mangle]
pub extern "C" fn drop_engine_call(engine: *mut DropEngine, command: *const c_char) {
    if engine.is_null() || command.is_null() {
        return;
    }
    // SAFETY: the caller passes a pointer returned by drop_engine_new.
    let engine = unsafe { &*engine };
    let Ok(text) = unsafe { std::ffi::CStr::from_ptr(command) }.to_str() else {
        return;
    };
    if let Some(tx) = &engine.tx {
        let _ = tx.send(text.to_string());
    }
}

#[no_mangle]
pub extern "C" fn drop_engine_free(engine: *mut DropEngine) {
    if engine.is_null() {
        return;
    }
    let mut engine = unsafe { Box::from_raw(engine) };
    engine.tx.take();
    if let Some(join) = engine.join.take() {
        let _ = join.join();
    }
}
