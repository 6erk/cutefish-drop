import 'dart:async';

import 'package:flutter/material.dart';
import 'package:flutter/services.dart';
import 'package:localsend_app/config/theme.dart';
import 'package:localsend_app/gen/strings.g.dart';
import 'package:localsend_app/pages/receive_options_page.dart';
import 'package:localsend_app/pages/verify_page.dart';
import 'package:localsend_app/pages/web_share_page.dart';
import 'package:localsend_app/provider/favorites_provider.dart';
import 'package:localsend_app/provider/selection/selected_receiving_files_provider.dart';
import 'package:localsend_app/util/device_type_ext.dart';
import 'package:localsend_app/util/favorites.dart';
import 'package:localsend_app/util/native/platform_check.dart';
import 'package:localsend_app/util/native/taskbar_helper.dart';
import 'package:localsend_app/util/ui/snackbar.dart';
import 'package:localsend_app/widget/cutefish.dart';
import 'package:localsend_app/widget/device_bage.dart';
import 'package:localsend_isolates/model/device.dart';
import 'package:localsend_isolates/model/dto/file_dto.dart';
import 'package:localsend_isolates/model/session_status.dart';
import 'package:refena_flutter/addons.dart';
import 'package:refena_flutter/refena_flutter.dart';
import 'package:routerino/routerino.dart';
import 'package:url_launcher/url_launcher.dart';

class ReceivePageVm {
  final SessionStatus? status;
  final Device sender;

  /// Show verify button and device model.
  final bool showSenderInfo;
  final List<FileDto> files;
  final String? message;
  final bool isLink;
  final void Function() onAccept;
  final void Function() onDecline;
  final void Function() onClose;

  ReceivePageVm({
    required this.status,
    required this.sender,
    required this.showSenderInfo,
    required this.files,
    required this.message,
    required this.onAccept,
    required this.onDecline,
    required this.onClose,
  }) : isLink = message != null && !message.trim().contains(RegExp(r'\s')) && (Uri.tryParse(message.trim())?.isAbsolute ?? false);
}

/// The incoming request: one card with who is asking, what for, and the
/// desktop's footer buttons (Decline at the start, Accept at the end).
class ReceivePage extends StatefulWidget {
  final ViewProvider<ReceivePageVm> vm;

  const ReceivePage(this.vm);

  @override
  State<ReceivePage> createState() => _ReceivePageState();
}

class _ReceivePageState extends State<ReceivePage> with Refena {
  @override
  Widget build(BuildContext context) {
    final vm = context.watch(
      widget.vm,
      listener: (prev, next) {
        if (prev.status != next.status) {
          // ignore: discarded_futures
          TaskbarHelper.visualizeStatus(next.status);
        }
      },
    );

    if (vm.status == null && vm.message == null) {
      return const Scaffold(
        body: SizedBox(),
      );
    }

    final senderFavoriteEntry = ref.watch(favoritesProvider.select((state) => state.findDevice(vm.sender)));

    return ViewModelBuilder(
      provider: (ref) => widget.vm,
      dispose: (ref) {
        ref.dispose(widget.vm);
        unawaited(TaskbarHelper.clearProgressBar());
      },
      builder: (context, vm) {
        final palette = CutefishPalette.of(context);
        final alias = senderFavoriteEntry?.alias ?? vm.sender.alias;
        final compact = vm.message != null && MediaQuery.of(context).size.height < 560;
        return PopScope(
          onPopInvokedWithResult: (didPop, result) {
            if (didPop) {
              vm.onDecline();
            }
          },
          canPop: true,
          child: FocusScope(
            // Nothing inside is focused at first, so Enter can accept and the arrow keys enter the page the default way.
            autofocus: true,
            onKeyEvent: (node, event) => _onKeyEvent(vm, node, event),
            child: Scaffold(
              body: SafeArea(
                child: Center(
                  child: SingleChildScrollView(
                    padding: const EdgeInsets.all(24),
                    child: ConstrainedBox(
                      constraints: const BoxConstraints(maxWidth: 460),
                      child: CutefishCard(
                        padding: const EdgeInsets.fromLTRB(24, 24, 24, 20),
                        child: Column(
                          mainAxisSize: MainAxisSize.min,
                          crossAxisAlignment: CrossAxisAlignment.stretch,
                          children: [
                            if (vm.showSenderInfo && !compact) ...[
                              Center(
                                child: CutefishIconTile(
                                  size: 64,
                                  background: palette.alternateBackground,
                                  child: Icon(vm.sender.deviceType.icon, size: 34, color: palette.text.withValues(alpha: 0.72)),
                                ),
                              ),
                              const SizedBox(height: 14),
                            ],
                            if (alias.isNotEmpty)
                              FittedBox(
                                fit: BoxFit.scaleDown,
                                child: Text(
                                  alias,
                                  textAlign: TextAlign.center,
                                  style: TextStyle(
                                    fontSize: compact ? 19 : 22,
                                    fontWeight: FontWeight.w700,
                                    color: palette.text,
                                    height: 1.25,
                                  ),
                                ),
                              ),
                            if (vm.showSenderInfo && vm.sender.deviceModel != null) ...[
                              const SizedBox(height: 8),
                              Center(
                                child: DeviceBadge(
                                  backgroundColor: palette.alternateBackground,
                                  foregroundColor: palette.disabledText,
                                  label: vm.sender.deviceModel!,
                                ),
                              ),
                            ],
                            const SizedBox(height: 10),
                            Text(
                              vm.message != null
                                  ? (vm.isLink ? t.receivePage.subTitleLink : t.receivePage.subTitleMessage)
                                  : t.receivePage.subTitle(n: vm.files.length),
                              textAlign: TextAlign.center,
                              style: TextStyle(fontSize: compact ? 13 : 14, color: palette.text.withValues(alpha: 0.85), height: 1.35),
                            ),
                            if (vm.showSenderInfo && vm.message == null)
                              Padding(
                                padding: const EdgeInsets.only(top: 12),
                                child: Wrap(
                                  alignment: WrapAlignment.center,
                                  spacing: 8,
                                  runSpacing: 8,
                                  children: [
                                    CutefishPillButton(
                                      label: t.verifyPage.title,
                                      icon: Icons.verified_user,
                                      onTap: !vm.sender.https
                                          ? null
                                          : () async => await context.push(
                                              () => VerifyPage(
                                                fingerprint: CombinedFingerprint.load(context, vm.sender.fingerprint),
                                              ),
                                            ),
                                    ),
                                    CutefishPillButton(
                                      label: t.receiveOptionsPage.title,
                                      icon: Icons.settings,
                                      onTap: () async {
                                        await context.push(() => ReceiveOptionsPage(vm));
                                      },
                                    ),
                                  ],
                                ),
                              ),
                            if (vm.message != null) ...[
                              const SizedBox(height: 14),
                              CutefishCard(
                                color: palette.alternateBackground,
                                padding: const EdgeInsets.all(12),
                                child: ConstrainedBox(
                                  constraints: BoxConstraints(maxHeight: compact ? 64 : 110, minHeight: 44),
                                  child: SingleChildScrollView(
                                    child: SelectableText(vm.message!, style: TextStyle(fontSize: 13, color: palette.text)),
                                  ),
                                ),
                              ),
                              const SizedBox(height: 12),
                              Wrap(
                                alignment: WrapAlignment.center,
                                spacing: 8,
                                runSpacing: 8,
                                children: [
                                  if (vm.showSenderInfo)
                                    CutefishPillButton(
                                      label: t.verifyPage.title,
                                      icon: Icons.verified_user,
                                      onTap: () async => await context.push(
                                        () => VerifyPage(
                                          fingerprint: CombinedFingerprint.load(context, vm.sender.fingerprint),
                                        ),
                                      ),
                                    ),
                                  CutefishPillButton(
                                    label: t.general.copy,
                                    icon: Icons.copy,
                                    onTap: () {
                                      unawaited(
                                        Clipboard.setData(ClipboardData(text: vm.message!)),
                                      );
                                      if (checkPlatformIsDesktop()) {
                                        context.showSnackBar(t.general.copiedToClipboard);
                                      }
                                      vm.onAccept();
                                      context.global.dispatch(NavigateAction.popUntil<WebSharePage>());
                                    },
                                  ),
                                  if (vm.isLink)
                                    CutefishPillButton(
                                      label: t.general.open,
                                      icon: Icons.open_in_new,
                                      prominent: true,
                                      onTap: () {
                                        // ignore: discarded_futures
                                        launchUrl(Uri.parse(vm.message!), mode: LaunchMode.externalApplication);
                                        vm.onAccept();
                                        context.global.dispatch(NavigateAction.popUntil<WebSharePage>());
                                        return;
                                      },
                                    ),
                                ],
                              ),
                              const SizedBox(height: 16),
                            ],
                            const SizedBox(height: 14),
                            _Actions(vm),
                          ],
                        ),
                      ),
                    ),
                  ),
                ),
              ),
            ),
          ),
        );
      },
    );
  }

  KeyEventResult _onKeyEvent(ReceivePageVm vm, FocusNode node, KeyEvent event) {
    final keyboard = HardwareKeyboard.instance;
    if (vm.message != null ||
        vm.status == SessionStatus.canceledBySender ||
        event is! KeyDownEvent ||
        keyboard.isControlPressed ||
        keyboard.isShiftPressed ||
        keyboard.isAltPressed ||
        keyboard.isMetaPressed) {
      return KeyEventResult.ignored;
    }
    switch (event.logicalKey) {
      case LogicalKeyboardKey.escape:
        vm.onDecline();
        context.global.dispatch(NavigateAction.popUntil<WebSharePage>());
        return KeyEventResult.handled;
      // Only while no button is focused, so that Enter still activates the focused button.
      // Select is the OK key of a D-pad center of a TV remote.
      case LogicalKeyboardKey.enter || LogicalKeyboardKey.numpadEnter || LogicalKeyboardKey.select when node.hasPrimaryFocus:
        if (ref.read(selectedReceivingFilesProvider).isNotEmpty) {
          vm.onAccept();
        }
        return KeyEventResult.handled;
    }
    return KeyEventResult.ignored;
  }
}

class _Actions extends StatelessWidget {
  final ReceivePageVm vm;

  const _Actions(this.vm);

  @override
  Widget build(BuildContext context) {
    final selectedFiles = context.watch(selectedReceivingFilesProvider);
    final palette = CutefishPalette.of(context);

    if (vm.message != null) {
      return Row(
        mainAxisAlignment: MainAxisAlignment.center,
        children: [
          CutefishPillButton(
            label: t.general.close,
            icon: Icons.close,
            onTap: () {
              vm.onAccept();
              context.global.dispatch(NavigateAction.popUntil<WebSharePage>());
            },
          ),
        ],
      );
    }

    if (vm.status == SessionStatus.canceledBySender) {
      return Column(
        children: [
          Padding(
            padding: const EdgeInsets.only(bottom: 14),
            child: Text(
              t.receivePage.canceled,
              style: TextStyle(color: palette.warningText, fontSize: 12.5),
              textAlign: TextAlign.center,
            ),
          ),
          Center(
            child: CutefishPillButton(
              label: t.general.close,
              icon: Icons.check_circle,
              onTap: () {
                vm.onClose();
                context.global.dispatch(NavigateAction.popUntil<WebSharePage>());
              },
            ),
          ),
        ],
      );
    }

    void decline() {
      vm.onDecline();
      context.global.dispatch(NavigateAction.popUntil<WebSharePage>());
    }

    final onAccept = selectedFiles.isEmpty ? null : vm.onAccept;

    return Row(
      mainAxisAlignment: MainAxisAlignment.spaceBetween,
      children: [
        CutefishPillButton(
          label: t.general.decline,
          icon: Icons.close,
          onTap: decline,
        ),
        CutefishPillButton(
          label: t.general.accept,
          icon: Icons.check_circle,
          prominent: true,
          onTap: onAccept,
        ),
      ],
    );
  }
}
