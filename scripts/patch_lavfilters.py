#!/usr/bin/env python3
"""Idempotent anchor-based patcher to add AV3A support and link molan_av3a.lib in LAVFilters."""

from pathlib import Path
import sys


def patch_once(path: Path, marker: str, anchor: str, replacement: str) -> None:
    text = path.read_text(encoding="utf-8")
    if marker in text:
        print(f"[skip] {path.name} already patched ({marker})")
        return
    if anchor not in text:
        raise RuntimeError(f"Anchor not found in {path}: {anchor!r}")
    count = text.count(anchor)
    if count != 1:
        raise RuntimeError(f"Anchor matched {count} times in {path}: {anchor!r}")
    path.write_text(text.replace(anchor, replacement, 1), encoding="utf-8", newline="\n")
    print(f"[ok]   patched {path}")


def main() -> int:
    if len(sys.argv) != 2:
        print(f"Usage: {sys.argv[0]} <lavfilters_dir>", file=sys.stderr)
        return 2

    lav_dir = Path(sys.argv[1]).resolve()
    if not lav_dir.is_dir():
        raise FileNotFoundError(f"LAVFilters dir not found: {lav_dir}")

    # 1. common/includes/moreuuids.h — add WAVE_FORMAT_AV3A / MEDIASUBTYPE_AV3A
    patch_once(
        lav_dir / "common" / "includes" / "moreuuids.h",
        "MEDIASUBTYPE_AV3A",
        "#define WAVE_FORMAT_OPUS_OLD mmioFOURCC('O', 'P', 'U', 'S')\n"
        "DEFINE_GUID(MEDIASUBTYPE_OPUS_OLD, WAVE_FORMAT_OPUS_OLD, 0x000, 0x0010, 0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71);\n",
        "#define WAVE_FORMAT_OPUS_OLD mmioFOURCC('O', 'P', 'U', 'S')\n"
        "DEFINE_GUID(MEDIASUBTYPE_OPUS_OLD, WAVE_FORMAT_OPUS_OLD, 0x000, 0x0010, 0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71);\n"
        "\n"
        "#define WAVE_FORMAT_AV3A mmioFOURCC('A', 'V', '3', 'A')\n"
        "DEFINE_GUID(MEDIASUBTYPE_AV3A, WAVE_FORMAT_AV3A, 0x000, 0x0010, 0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71);\n"
        "#define WAVE_FORMAT_av3a mmioFOURCC('a', 'v', '3', 'a')\n"
        "DEFINE_GUID(MEDIASUBTYPE_av3a, WAVE_FORMAT_av3a, 0x000, 0x0010, 0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71);\n",
    )

    # 2. include/LAVAudioSettings.h — add Codec_AV3A before Codec_AudioNB
    patch_once(
        lav_dir / "include" / "LAVAudioSettings.h",
        "Codec_AV3A",
        "    Codec_IMC,\n\n    Codec_AudioNB // Number of entries (do not use when dynamically linking)\n",
        "    Codec_IMC,\n    Codec_AV3A,\n\n    Codec_AudioNB // Number of entries (do not use when dynamically linking)\n",
    )

    # 3. decoder/LAVAudio/Media.cpp — register subtype map, pin type, and codec config
    media_cpp = lav_dir / "decoder" / "LAVAudio" / "Media.cpp"
    patch_once(
        media_cpp,
        "{ &MEDIASUBTYPE_AV3A,         AV_CODEC_ID_AV3A",
        "  { &MEDIASUBTYPE_OPUS_OLD,     AV_CODEC_ID_OPUS     },\n",
        "  { &MEDIASUBTYPE_OPUS_OLD,     AV_CODEC_ID_OPUS     },\n"
        "  { &MEDIASUBTYPE_AV3A,         AV_CODEC_ID_AV3A     },\n"
        "  { &MEDIASUBTYPE_av3a,         AV_CODEC_ID_AV3A     },\n",
    )
    patch_once(
        media_cpp,
        "{ &MEDIATYPE_Audio, &MEDIASUBTYPE_AV3A",
        "  { &MEDIATYPE_Audio, &MEDIASUBTYPE_OPUS_OLD     },\n",
        "  { &MEDIATYPE_Audio, &MEDIASUBTYPE_OPUS_OLD     },\n"
        "  { &MEDIATYPE_Audio, &MEDIASUBTYPE_AV3A         },\n"
        "  { &MEDIATYPE_Audio, &MEDIASUBTYPE_av3a         },\n",
    )
    patch_once(
        media_cpp,
        "CC_AV3A",
        '  { 1, { AV_CODEC_ID_IMC }},                          // CC_IMC\n',
        '  { 1, { AV_CODEC_ID_IMC }},                          // CC_IMC\n'
        '  { 1, { AV_CODEC_ID_AV3A }, "av3a", "AVS3-P3 Audio Vivid" }, // CC_AV3A\n',
    )

    # 4. build_ffmpeg_msvc.sh — enable av3a decoder and link molan_av3a.lib
    patch_once(
        lav_dir / "build_ffmpeg_msvc.sh",
        "molan_av3a.lib",
        '  EXTRA_LDFLAGS=""\n',
        '  THIRD_LIBDIR="$(cygpath -m "$(pwd)/../thirdparty/$archincdir/lib")"\n'
        '  EXTRA_LDFLAGS="-LIBPATH:$THIRD_LIBDIR molan_av3a.lib"\n',
    )
    patch_once(
        lav_dir / "build_ffmpeg_msvc.sh",
        "--enable-decoder=av3a",
        "    --enable-zlib                   \\\n",
        "    --enable-zlib                   \\\n"
        "    --enable-decoder=av3a           \\\n",
    )

    print("[done] LAVFilters AV3A patches applied successfully.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
