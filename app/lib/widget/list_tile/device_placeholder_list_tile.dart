import 'package:flutter/material.dart';
import 'package:localsend_app/config/theme.dart';
import 'package:localsend_app/provider/animation_provider.dart';
import 'package:localsend_app/util/device_type_ext.dart';
import 'package:localsend_app/widget/cutefish.dart';
import 'package:localsend_app/widget/device_bage.dart';
import 'package:localsend_app/widget/list_tile/custom_list_tile.dart';
import 'package:localsend_app/widget/opacity_slideshow.dart';
import 'package:localsend_isolates/model/device.dart';
import 'package:refena_flutter/refena_flutter.dart';

class DevicePlaceholderListTile extends StatelessWidget {
  const DevicePlaceholderListTile();

  @override
  Widget build(BuildContext context) {
    final animations = context.ref.watch(animationProvider);
    final palette = CutefishPalette.of(context);
    return CustomListTile(
      icon: CutefishIconTile(
        size: 40,
        child: OpacitySlideshow(
          durationMillis: 3000,
          running: animations,
          children: [
            ...DeviceType.values.map((d) => Icon(d.icon, size: 22, color: palette.text.withValues(alpha: 0.5))),
          ],
        ),
      ),
      title: const Visibility(
        visible: false,
        maintainSize: true,
        maintainAnimation: true,
        maintainState: true,
        // A workaround to have an implicit height
        child: Text('A', style: TextStyle(fontSize: 14)),
      ),
      subTitle: Wrap(
        runSpacing: 5,
        spacing: 6,
        children: [
          DeviceBadge(
            backgroundColor: palette.alternateBackground,
            foregroundColor: Colors.transparent,
            label: '       ',
          ),
          DeviceBadge(
            backgroundColor: palette.alternateBackground,
            foregroundColor: Colors.transparent,
            label: '              ',
          ),
        ],
      ),
    );
  }
}
