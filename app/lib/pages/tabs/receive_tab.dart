import 'package:flutter/material.dart';
import 'package:localsend_app/config/theme.dart';
import 'package:localsend_app/gen/strings.g.dart';
import 'package:localsend_app/model/state/server/server_state.dart';
import 'package:localsend_app/pages/changelog_page.dart';
import 'package:localsend_app/pages/home_page.dart';
import 'package:localsend_app/pages/home_page_controller.dart';
import 'package:localsend_app/pages/receive_history_page.dart';
import 'package:localsend_app/pages/web_share_page.dart';
import 'package:localsend_app/provider/animation_provider.dart';
import 'package:localsend_app/provider/local_ip_provider.dart';
import 'package:localsend_app/provider/network/server/server_provider.dart';
import 'package:localsend_app/provider/settings_provider.dart';
import 'package:localsend_app/provider/whats_new_provider.dart';
import 'package:localsend_app/util/ip_helper.dart';
import 'package:localsend_app/widget/custom_icon_button.dart';
import 'package:localsend_app/widget/cutefish.dart';
import 'package:localsend_app/widget/dialogs/whats_new_dialog.dart';
import 'package:localsend_app/widget/local_send_logo.dart';
import 'package:localsend_app/widget/rotating_widget.dart';
import 'package:refena_flutter/addons.dart';
import 'package:refena_flutter/refena_flutter.dart';
import 'package:routerino/routerino.dart';

class ReceiveTab extends StatefulWidget {
  const ReceiveTab();

  @override
  State<ReceiveTab> createState() => _ReceiveTabState();
}

class _ReceiveTabState extends State<ReceiveTab> {
  /// Whether the advanced network info is shown.
  bool _showAdvanced = false;

  @override
  Widget build(BuildContext context) {
    final alias = context.watch(settingsProvider.select((s) => s.alias));
    final serverState = context.watch(serverProvider);
    final localIps = context.watch(localIpProvider.select((s) => s.localIps));
    final palette = CutefishPalette.of(context);
    final ids = localIps.map((ip) => '#${ip.visualId}').toSet().join(' ');

    return Column(
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        CutefishPageHeader(
          title: t.receiveTab.title,
          subtitle: serverState == null ? t.general.offline : (ids.isEmpty ? (serverState.alias) : ids),
          actions: [
            if (!_showAdvanced)
              CustomIconButton(
                onPressed: () async {
                  await context.push(() => const ReceiveHistoryPage());
                },
                child: const Icon(Icons.history),
              ),
            CustomIconButton(
              key: const ValueKey('info-btn'),
              onPressed: () => setState(() => _showAdvanced = !_showAdvanced),
              child: const Icon(Icons.info_outline),
            ),
          ],
        ),
        Expanded(
          child: ListView(
            padding: const EdgeInsets.fromLTRB(24, 8, 24, 24),
            children: [
              Center(
                child: ConstrainedBox(
                  constraints: const BoxConstraints(maxWidth: 620),
                  child: Column(
                    crossAxisAlignment: CrossAxisAlignment.stretch,
                    children: [
                      CutefishCard(
                        padding: const EdgeInsets.all(18),
                        child: Row(
                          children: [
                            CutefishIconTile(
                              size: 64,
                              background: palette.alternateBackground,
                              child: Consumer(
                                builder: (context, ref) {
                                  final animations = ref.watch(animationProvider);
                                  final activeTab = ref.watch(homePageControllerProvider.select((state) => state.currentTab));
                                  return RotatingWidget(
                                    duration: const Duration(seconds: 15),
                                    spinning: serverState != null && animations && activeTab == HomeTab.receive,
                                    child: const LocalSendLogo(withText: false, size: 38),
                                  );
                                },
                              ),
                            ),
                            const SizedBox(width: 16),
                            Expanded(
                              child: Column(
                                crossAxisAlignment: CrossAxisAlignment.start,
                                mainAxisSize: MainAxisSize.min,
                                children: [
                                  Text(
                                    serverState?.alias ?? alias,
                                    maxLines: 1,
                                    overflow: TextOverflow.ellipsis,
                                    style: TextStyle(fontSize: 21, fontWeight: FontWeight.w700, color: palette.text, height: 1.2),
                                  ),
                                  const SizedBox(height: 5),
                                  Row(
                                    children: [
                                      Container(
                                        width: 7,
                                        height: 7,
                                        decoration: BoxDecoration(
                                          shape: BoxShape.circle,
                                          color: serverState == null ? palette.disabledText.withValues(alpha: 0.6) : const Color(0xFF35BF56),
                                        ),
                                      ),
                                      const SizedBox(width: 7),
                                      Expanded(
                                        child: Text(
                                          serverState == null ? t.general.offline : ids,
                                          maxLines: 1,
                                          overflow: TextOverflow.ellipsis,
                                          style: TextStyle(fontSize: 13.5, color: palette.disabledText),
                                        ),
                                      ),
                                    ],
                                  ),
                                ],
                              ),
                            ),
                          ],
                        ),
                      ),
                      const SizedBox(height: CutefishMetrics.cardSpacing),
                      Row(
                        children: [
                          OutlinedButton.icon(
                            onPressed: () async {
                              await context.global.dispatchAsync(NavigateAction.push(const WebSharePage()));
                            },
                            icon: const Icon(Icons.language),
                            label: Text(t.receiveTab.link),
                          ),
                          const Spacer(),
                          const Flexible(child: _WhatsNewBanner()),
                        ],
                      ),
                      if (_showAdvanced) ...[
                        const SizedBox(height: CutefishMetrics.cardSpacing),
                        CutefishCard(
                          padding: const EdgeInsets.symmetric(vertical: 4),
                          child: _InfoBox(serverState: serverState, localIps: localIps),
                        ),
                      ],
                      const SizedBox(height: 18),
                      Text(
                        t.sendTab.help,
                        textAlign: TextAlign.center,
                        style: TextStyle(fontSize: 12.5, color: palette.disabledText),
                      ),
                    ],
                  ),
                ),
              ),
            ],
          ),
        ),
      ],
    );
  }
}

/// Announces the release the app was just updated to, see [whatsNewBannerProvider].
class _WhatsNewBanner extends StatelessWidget {
  const _WhatsNewBanner();

  @override
  Widget build(BuildContext context) {
    final release = context.watch(whatsNewBannerProvider);
    if (release == null) {
      return const SizedBox();
    }
    final palette = CutefishPalette.of(context);

    void dismiss() => context.ref.notifier(whatsNewBannerProvider).setState((_) => null);

    return Material(
      color: palette.secondBackground,
      borderRadius: BorderRadius.circular(CutefishMetrics.mediumRadius),
      clipBehavior: Clip.antiAlias,
      child: InkWell(
        onTap: () async {
          final ref = context.ref;
          final showChangelog = await WhatsNewDialog.open(context, release);
          ref.notifier(whatsNewBannerProvider).setState((_) => null);
          if (showChangelog) {
            await ref.global.dispatchAsync(NavigateAction.push(const ChangelogPage()));
          }
        },
        child: Padding(
          padding: const EdgeInsets.only(left: 12),
          child: Row(
            mainAxisSize: MainAxisSize.min,
            children: [
              Icon(Icons.auto_awesome, size: 16, color: palette.highlight),
              const SizedBox(width: 8),
              Flexible(
                child: Text(
                  t.whatsNewPage.title(version: release.version),
                  maxLines: 1,
                  overflow: TextOverflow.ellipsis,
                  style: const TextStyle(fontSize: 12.5),
                ),
              ),
              IconButton(
                onPressed: dismiss,
                tooltip: t.general.close,
                iconSize: 15,
                visualDensity: VisualDensity.compact,
                icon: const Icon(Icons.close),
              ),
            ],
          ),
        ),
      ),
    );
  }
}

/// The alias, addresses and port the other devices see, in card rows.
class _InfoBox extends StatelessWidget {
  final ServerState? serverState;
  final List<String> localIps;

  const _InfoBox({required this.serverState, required this.localIps});

  @override
  Widget build(BuildContext context) {
    final palette = CutefishPalette.of(context);
    final valueStyle = TextStyle(fontSize: 13, color: palette.text.withValues(alpha: 0.7));
    return Column(
      mainAxisSize: MainAxisSize.min,
      children: [
        CutefishRow(
          label: t.receiveTab.infoBox.alias,
          trailing: SelectableText(serverState?.alias ?? '-', style: valueStyle),
        ),
        CutefishRow(
          label: t.receiveTab.infoBox.ip,
          trailing: Column(
            crossAxisAlignment: CrossAxisAlignment.end,
            mainAxisSize: MainAxisSize.min,
            children: [
              if (localIps.isEmpty) Text(t.general.unknown, style: valueStyle),
              ...localIps.map((ip) => SelectableText(ip, style: valueStyle)),
            ],
          ),
        ),
        CutefishRow(
          label: t.receiveTab.infoBox.port,
          trailing: SelectableText(serverState?.port.toString() ?? '-', style: valueStyle),
          showDivider: false,
        ),
      ],
    );
  }
}
