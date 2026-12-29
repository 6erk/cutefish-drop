import 'package:flutter/material.dart';
import 'package:localsend_app/config/theme.dart';
import 'package:localsend_app/util/device_type_ext.dart';
import 'package:localsend_app/widget/custom_progress_bar.dart';
import 'package:localsend_app/widget/cutefish.dart';
import 'package:localsend_app/widget/device_bage.dart';
import 'package:localsend_app/widget/list_tile/custom_list_tile.dart';
import 'package:localsend_isolates/model/device.dart';

class DeviceListTile extends StatelessWidget {
  final Device device;
  final bool isFavorite;

  /// If not null, this name is used instead of [Device.alias].
  /// This is the case when the device is marked as favorite.
  final String? nameOverride;

  final String? info;
  final double? progress;
  final VoidCallback? onTap;
  final VoidCallback? onDetailsTap;

  const DeviceListTile({
    required this.device,
    this.isFavorite = false,
    this.nameOverride,
    this.info,
    this.progress,
    this.onTap,
    this.onDetailsTap,
  });

  @override
  Widget build(BuildContext context) {
    final palette = CutefishPalette.of(context);
    final badgeColor = palette.alternateBackground;
    final badgeText = palette.disabledText;
    return CustomListTile(
      icon: CutefishIconTile(
        size: 40,
        child: Icon(device.deviceType.icon, size: 22, color: palette.text.withValues(alpha: 0.72)),
      ),
      title: Row(
        mainAxisSize: MainAxisSize.min,
        children: [
          Flexible(
            child: Text(
              nameOverride ?? device.alias,
              maxLines: 1,
              overflow: TextOverflow.ellipsis,
              style: TextStyle(fontSize: 14, fontWeight: FontWeight.w600, color: palette.text),
            ),
          ),
          if (isFavorite) ...[
            const SizedBox(width: 5),
            Icon(Icons.favorite, size: 13, color: palette.highlight),
          ],
        ],
      ),
      trailing: onDetailsTap != null
          ? IconButton(
              icon: const Icon(Icons.info_outline),
              iconSize: 17,
              visualDensity: VisualDensity.compact,
              onPressed: onDetailsTap,
            )
          : null,
      subTitle: Wrap(
        runSpacing: 5,
        spacing: 6,
        crossAxisAlignment: WrapCrossAlignment.center,
        children: [
          if (info != null)
            Text(info!, style: TextStyle(color: palette.disabledText, fontSize: 12.5))
          else if (progress != null)
            Padding(
              padding: const EdgeInsets.symmetric(vertical: 5),
              child: CustomProgressBar(progress: progress!),
            )
          else ...[
            if (device.ip != null)
              DeviceBadge(
                backgroundColor: badgeColor,
                foregroundColor: badgeText,
                label: device.https ? 'HTTPS' : 'HTTP',
              )
            else
              DeviceBadge(
                backgroundColor: badgeColor,
                foregroundColor: badgeText,
                label: 'WebRTC',
              ),
            if (device.deviceModel != null)
              DeviceBadge(
                backgroundColor: badgeColor,
                foregroundColor: badgeText,
                label: device.deviceModel!,
              ),
          ],
        ],
      ),
      onTap: onTap,
    );
  }
}
