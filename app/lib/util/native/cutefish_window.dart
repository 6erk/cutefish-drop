import 'dart:convert';

import 'package:dbus/dbus.dart';
import 'package:flutter/foundation.dart';
import 'package:localsend_app/config/app_info.dart';
import 'package:localsend_app/util/native/platform_check.dart';
import 'package:logging/logging.dart';

final _logger = Logger('CutefishWindow');

const _service = 'org.cutefish.WindowDebug1';
const _interface = 'org.cutefish.WindowDebug1';
final _path = DBusObjectPath('/org/cutefish/WindowDebug1');
const _appId = kAppId;

/// Asks the Cutefish compositor to restore and raise this app's window.
///
/// On Wayland a client cannot raise or unminimize its own window, so the
/// window stays behind another one or minimized otherwise. Cutefish's
/// window service is the only way for an app to come forward there. Returns
/// whether a window was asked to come forward; false on other desktops.
Future<bool> activateCutefishWindow() async {
  if (!checkPlatform([TargetPlatform.linux]) || checkPlatformIsNotWaylandDesktop()) {
    return false;
  }
  final client = DBusClient.session();
  try {
    final owner = await client.callMethod(
      destination: 'org.freedesktop.DBus',
      path: DBusObjectPath('/org/freedesktop/DBus'),
      interface: 'org.freedesktop.DBus',
      name: 'NameHasOwner',
      values: [const DBusString(_service)],
      replySignature: DBusSignature('b'),
    );
    if (!owner.returnValues[0].asBoolean()) {
      return false;
    }
    final result = await client.callMethod(
      destination: _service,
      path: _path,
      interface: _interface,
      name: 'ListWindows',
      values: [],
      replySignature: DBusSignature('s'),
    );
    final windows = jsonDecode(result.returnValues[0].asString());
    if (windows is! List) {
      return false;
    }
    for (final window in windows) {
      if (window is! Map || window['role'] != 'normal' || window['appId'] != _appId) {
        continue;
      }
      final id = int.tryParse('${window['id']}');
      if (id == null) {
        continue;
      }
      // Restore first: a minimized window must come back before it can take focus.
      for (final method in ['RestoreWindow', 'ActivateWindow']) {
        await client.callMethod(
          destination: _service,
          path: _path,
          interface: _interface,
          name: method,
          values: [DBusUint64(id)],
          replySignature: DBusSignature('b'),
        );
      }
      return true;
    }
    return false;
  } catch (e) {
    _logger.fine('Cutefish window activation failed: $e');
    return false;
  } finally {
    try {
      await client.close();
    } catch (_) {}
  }
}
