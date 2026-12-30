import 'dart:async';
import 'dart:io';

import 'package:dbus/dbus.dart';
import 'package:flutter/foundation.dart';
import 'package:localsend_app/config/app_info.dart';
import 'package:localsend_app/gen/assets.gen.dart';
import 'package:localsend_app/util/native/platform_check.dart';
import 'package:logging/logging.dart';
import 'package:path/path.dart' as p;

final _logger = Logger('CutefishNotification');

/// An incoming request shown on the desktop's notification server. Cutefish
/// draws it as a banner with action buttons and reports the pressed button
/// back over D-Bus: `default` when the banner itself is clicked, `accept` and
/// `decline` for the two buttons.
class CutefishNotification {
  final int id;
  final DBusClient _client;
  final void Function(String actionKey) _onAction;
  final void Function()? _onClosed;
  final List<StreamSubscription<DBusSignal>> _subscriptions = [];
  bool _closed = false;
  bool _released = false;

  CutefishNotification._(this.id, this._client, this._onAction, this._onClosed);

  static const _service = 'org.freedesktop.Notifications';
  static const _interface = 'org.freedesktop.Notifications';
  static const _cutefishService = 'org.cutefish.Notification';
  static const _cutefishInterface = 'org.cutefish.Notification';
  static const _desktopEntry = kDesktopEntry;
  static final _path = DBusObjectPath('/org/freedesktop/Notifications');
  static final _cutefishPath = DBusObjectPath('/Notification');

  /// True once the server removed the banner: a button was pressed, it was
  /// dismissed, or the request ended.
  bool get isClosed => _closed;

  /// Shows the banner and returns its handle, or null when the user would not
  /// see a banner: no notification server answers, or Cutefish is set to keep
  /// quiet (Do Not Disturb, or this app set to Center Only / Off). The caller
  /// then brings the window forward instead.
  static Future<CutefishNotification?> show({
    required String summary,
    required String body,
    required String acceptLabel,
    required String declineLabel,
    required void Function(String actionKey) onAction,
    void Function()? onClosed,
  }) async {
    if (!checkPlatform([TargetPlatform.linux])) {
      return null;
    }
    if (!await _bannersAllowed()) {
      return null;
    }

    final client = DBusClient.session();
    final actions = DBusSignalStream(client, interface: _interface, name: 'ActionInvoked', path: _path);
    final closed = DBusSignalStream(client, interface: _interface, name: 'NotificationClosed', path: _path);

    // Listen before Notify: a fast button press or an immediate close must not
    // fall between the call and the listener. Signals that arrive before the
    // id is known wait in [pending] and are handled once it is.
    CutefishNotification? created;
    var ready = false;
    final pending = <void Function()>[];
    void dispatch(String action, int signalId) {
      final notification = created;
      if (notification == null || signalId != notification.id) {
        return;
      }
      if (action == 'closed') {
        notification._markClosed();
      } else {
        notification._onAction(action);
      }
    }

    final actionSubscription = actions.listen(
      (signal) {
        if (signal.values.length < 2) {
          return;
        }
        final signalId = signal.values[0].asUint32();
        final action = signal.values[1].asString();
        if (ready) {
          dispatch(action, signalId);
        } else {
          pending.add(() => dispatch(action, signalId));
        }
      },
      onError: (Object e) => _logger.warning('Notification action stream failed', e),
    );
    final closedSubscription = closed.listen(
      (signal) {
        if (signal.values.isEmpty) {
          return;
        }
        final signalId = signal.values[0].asUint32();
        if (ready) {
          dispatch('closed', signalId);
        } else {
          pending.add(() => dispatch('closed', signalId));
        }
      },
      onError: (Object e) => _logger.warning('Notification closed stream failed', e),
    );

    try {
      final object = DBusRemoteObject(client, name: _service, path: _path);
      final result = await object.callMethod(
        _interface,
        'Notify',
        [
          DBusString(kAppName),
          DBusUint32(0),
          DBusString(_iconPath()),
          DBusString(summary),
          DBusString(body),
          DBusArray.string(['default', '', 'accept', acceptLabel, 'decline', declineLabel]),
          DBusDict(DBusSignature('s'), DBusSignature('v'), {
            DBusString('desktop-entry'): DBusVariant(DBusString(_desktopEntry)),
            DBusString('urgency'): DBusVariant(DBusByte(1)),
          }),
          // 0: the request waits until the user answers it.
          DBusInt32(0),
        ],
        replySignature: DBusSignature('u'),
      );
      final notification = CutefishNotification._(result.returnValues[0].asUint32(), client, onAction, onClosed);
      notification._subscriptions.addAll([actionSubscription, closedSubscription]);
      created = notification;
      ready = true;
      for (final signal in pending) {
        signal();
      }
      pending.clear();
      return notification;
    } catch (e) {
      _logger.warning('Could not show the desktop notification: $e');
      unawaited(actionSubscription.cancel());
      unawaited(closedSubscription.cancel());
      try {
        await client.close();
      } catch (_) {}
      return null;
    }
  }

  /// Removes the banner from the screen and frees the bus connection.
  Future<void> close() async {
    if (_released) {
      return;
    }
    _closed = true;
    try {
      final object = DBusRemoteObject(_client, name: _service, path: _path);
      await object.callMethod(_interface, 'CloseNotification', [DBusUint32(id)]);
    } catch (e) {
      _logger.fine('Closing the notification failed: $e');
    }
    await _release();
  }

  void _markClosed() {
    if (_closed) {
      return;
    }
    _closed = true;
    unawaited(_release());
    _onClosed?.call();
  }

  Future<void> _release() async {
    if (_released) {
      return;
    }
    _released = true;
    for (final subscription in _subscriptions) {
      unawaited(subscription.cancel());
    }
    _subscriptions.clear();
    try {
      await _client.close();
    } catch (_) {}
  }

  /// Cutefish keeps quiet during Do Not Disturb and for an app set to Center
  /// Only or Off: Notify still succeeds, but no banner appears. Ask first so
  /// the caller can bring the window forward instead.
  static Future<bool> _bannersAllowed() async {
    final client = DBusClient.session();
    try {
      final owner = await client.callMethod(
        destination: 'org.freedesktop.DBus',
        path: DBusObjectPath('/org/freedesktop/DBus'),
        interface: 'org.freedesktop.DBus',
        name: 'NameHasOwner',
        values: [DBusString(_cutefishService)],
        replySignature: DBusSignature('b'),
      );
      if (!owner.returnValues[0].asBoolean()) {
        // Not a Cutefish desktop: the server shows what it is given.
        return true;
      }
      final cutefish = DBusRemoteObject(client, name: _cutefishService, path: _cutefishPath);
      final doNotDisturb = await cutefish.getProperty(_cutefishInterface, 'doNotDisturb');
      if (doNotDisturb.asBoolean()) {
        return false;
      }
      final applications = await cutefish.callMethod(_cutefishInterface, 'applications', []);
      for (final entry in applications.returnValues[0].asArray()) {
        final application = entry.asStringVariantDict();
        if (application['key']?.asString() != _desktopEntry) {
          continue;
        }
        // 0 = banners, 1 = center only, 2 = off.
        final mode = application['mode'];
        if (mode != null && mode.asInt32() != 0) {
          return false;
        }
      }
      return true;
    } catch (e) {
      _logger.fine('Could not read the Cutefish notification settings: $e');
      return true;
    } finally {
      try {
        await client.close();
      } catch (_) {}
    }
  }

  /// The app icon beside the notification. A path, so the shell draws the
  /// mark even when no icon theme names it.
  static String _iconPath() {
    try {
      for (final candidate in [
        '/usr/share/icons/hicolor/512x512/apps/cutefish-drop.png',
        p.join(p.dirname(Platform.resolvedExecutable), 'data', 'flutter_assets', Assets.img.logo512.path),
      ]) {
        if (File(candidate).existsSync()) {
          return candidate;
        }
      }
    } catch (_) {}
    return kDesktopEntry;
  }
}
