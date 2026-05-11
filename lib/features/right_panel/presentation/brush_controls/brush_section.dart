import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/ui/app_tooltip.dart';
import 'package:animation_app/shared/ui/section_label.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class BrushSection extends StatefulWidget {
  const BrushSection({
    required this.title,
    required this.child,
    super.key,
    this.initiallyExpanded = true,
  });

  final String title;
  final Widget child;
  final bool initiallyExpanded;

  @override
  State<BrushSection> createState() => _BrushSectionState();
}

class _BrushSectionState extends State<BrushSection>
    with AutomaticKeepAliveClientMixin<BrushSection> {
  late bool _expanded;

  @override
  void initState() {
    super.initState();
    _expanded = widget.initiallyExpanded;
  }

  @override
  Widget build(BuildContext context) {
    super.build(context);
    final colors = ColorScheme.of(context);
    return Container(
      padding: const EdgeInsets.symmetric(
        horizontal: AppDims.panelPadMd,
        vertical: AppDims.gapSm,
      ),
      decoration: BoxDecoration(
        color: colors.editorSectionSurface,
        borderRadius: BorderRadius.circular(AppDims.radius),
        border: Border.all(color: colors.editorControlBorder),
      ),
      child: Collapsible(
        isExpanded: _expanded,
        onExpansionChanged: (_) => setState(() => _expanded = !_expanded),
        children: [
          AppTooltip(
            message: _expanded ? 'Collapse section' : 'Expand section',
            alignment: Alignment.topRight,
            anchorAlignment: Alignment.bottomRight,
            child: CollapsibleTrigger(
              key: Key('brush-section-${widget.title}-trigger'),
              child: Row(
                mainAxisAlignment: MainAxisAlignment.start,
                children: [
                  SectionLabel(widget.title, textAlign: TextAlign.left),
                ],
              ),
            ),
          ),
          CollapsibleContent(
            child: Padding(
              padding: const EdgeInsets.only(
                top: AppDims.gapLg,
                left: AppDims.gapMd,
                right: AppDims.gapMd,
              ),
              child: widget.child,
            ),
          ),
        ],
      ),
    );
  }

  @override
  bool get wantKeepAlive => true;
}

class BrushSubsection extends StatelessWidget {
  const BrushSubsection({required this.title, required this.child, super.key});

  final String title;
  final Widget child;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return Container(
      padding: const EdgeInsets.all(AppDims.gapLg),
      decoration: BoxDecoration(
        color: colors.editorSubsectionSurface,
        borderRadius: BorderRadius.circular(AppDims.radiusSm),
        border: Border.all(color: colors.editorControlBorder),
      ),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        spacing: AppDims.gapMd,
        children: [
          Text(
            title,
            style: TextStyle(
              color: colors.foreground,
              fontSize: 12,
              height: 1,
              fontWeight: FontWeight.w800,
            ),
          ),
          child,
        ],
      ),
    );
  }
}
