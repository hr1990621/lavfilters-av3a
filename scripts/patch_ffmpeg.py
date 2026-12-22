#!/usr/bin/env python3
"""Idempotent anchor-based patcher to wire MOLAN-AV3A into LAV's FFmpeg tree."""

from pathlib import Path
import shutil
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
    if len(sys.argv) != 3:
        print(f"Usage: {sys.argv[0]} <ffmpeg_dir> <wrapper_c_path>", file=sys.stderr)
        return 2

    ffmpeg_dir = Path(sys.argv[1]).resolve()
    wrapper_src = Path(sys.argv[2]).resolve()

    if not ffmpeg_dir.is_dir():
        raise FileNotFoundError(f"FFmpeg dir not found: {ffmpeg_dir}")
    if not wrapper_src.is_file():
        raise FileNotFoundError(f"Wrapper file not found: {wrapper_src}")

    # 1. Copy libmolan_av3a.c into libavcodec/
    dst = ffmpeg_dir / "libavcodec" / "libmolan_av3a.c"
    shutil.copy2(wrapper_src, dst)
    print(f"[ok]   copied {dst}")

    # 2. libavcodec/codec_id.h — add AV_CODEC_ID_AV3A after AV_CODEC_ID_LC3
    patch_once(
        ffmpeg_dir / "libavcodec" / "codec_id.h",
        "AV_CODEC_ID_AV3A,",
        "    AV_CODEC_ID_LC3,\n\n    /* subtitle codecs */",
        "    AV_CODEC_ID_LC3,\n    AV_CODEC_ID_AV3A,\n\n    /* subtitle codecs */",
    )

    # 3. libavcodec/codec_desc.c — add descriptor for av3a
    patch_once(
        ffmpeg_dir / "libavcodec" / "codec_desc.c",
        "AV_CODEC_ID_AV3A",
        "    /* subtitle codecs */",
        """    {
        .id        = AV_CODEC_ID_AV3A,
        .type      = AVMEDIA_TYPE_AUDIO,
        .name      = "av3a",
        .long_name = NULL_IF_CONFIG_SMALL("AVS3-P3 Audio Vivid"),
        .props     = AV_CODEC_PROP_LOSSY,
    },

    /* subtitle codecs */""",
    )

    # 4. libavcodec/allcodecs.c — register ff_av3a_decoder
    patch_once(
        ffmpeg_dir / "libavcodec" / "allcodecs.c",
        "extern const FFCodec ff_av3a_decoder;",
        "extern const FFCodec ff_libopus_decoder;\n",
        "extern const FFCodec ff_libopus_decoder;\nextern const FFCodec ff_av3a_decoder;\n",
    )

    # 5. libavcodec/Makefile — compile libmolan_av3a.o when AV3A decoder is enabled
    patch_once(
        ffmpeg_dir / "libavcodec" / "Makefile",
        "OBJS-$(CONFIG_AV3A_DECODER)",
        "OBJS-$(CONFIG_LIBOPUS_DECODER)",
        "OBJS-$(CONFIG_AV3A_DECODER)               += libmolan_av3a.o\nOBJS-$(CONFIG_LIBOPUS_DECODER)",
    )

    # 6. libavformat/isom_tags.c — map MP4/M4A 'av3a' sample entry to AV_CODEC_ID_AV3A
    patch_once(
        ffmpeg_dir / "libavformat" / "isom_tags.c",
        "AV_CODEC_ID_AV3A",
        "    { AV_CODEC_ID_MPEGH_3D_AUDIO,  MKTAG('m', 'h', 'm', '1') }, /* MPEG-H 3D Audio bitstream */\n",
        "    { AV_CODEC_ID_MPEGH_3D_AUDIO,  MKTAG('m', 'h', 'm', '1') }, /* MPEG-H 3D Audio bitstream */\n"
        "    { AV_CODEC_ID_AV3A,            MKTAG('a', 'v', '3', 'a') }, /* AVS3-P3 Audio Vivid */\n",
    )

    # 7. libavformat/mpegts.c — map MPEG-TS registration descriptor 'AV3A' to AV_CODEC_ID_AV3A
    patch_once(
        ffmpeg_dir / "libavformat" / "mpegts.c",
        "AV_CODEC_ID_AV3A",
        "    { MKTAG('A', 'C', '-', '4'), AVMEDIA_TYPE_AUDIO, AV_CODEC_ID_AC4   },\n",
        "    { MKTAG('A', 'C', '-', '4'), AVMEDIA_TYPE_AUDIO, AV_CODEC_ID_AC4   },\n"
        "    { MKTAG('A', 'V', '3', 'A'), AVMEDIA_TYPE_AUDIO, AV_CODEC_ID_AV3A  },\n",
    )

    print("[done] FFmpeg AV3A patches applied successfully.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
