# Media Near-Future Reminders

Audience: project owner reminder note.

After FFmpeg media import foundation lands, remember the next important work:

## Tiered Resolutions

- Add preview quality tiers: full, half, third, quarter.
- Make viewport/playback able to choose lower tiers.
- Keep export full-resolution by default.
- Ensure cache keys include quality tier and output dimensions.

## Proxy Caches

- Generate lower-resolution media proxies for heavy video and image sequences.
- Store proxies under `AssetResolver`-managed cache roots.
- Keep proxy files disposable; project files should reference original media.
- Add clear UI state for original/proxy/draft playback.

## Retiming And Stretch

- Add explicit media speed/playback controls.
- Support stretch-to-layer-range as a retime operation, not a normal trim.
- Keep normal video/sequence trim semantics as source in/out cuts.
- Cache keys must include playback speed, retime mode, source in/out, and
  interpreted FPS.

## Export

- Build native FFmpeg export after media/render/cache basics are stable.
- First pass can render full-res FBO frames and feed encoder from RGBA readback.
- Later optimize with async readback/PBOs and hardware encoding.
- Export must respect media timing, effects, keyframes, proxies/draft settings,
  and final full-resolution quality rules.

