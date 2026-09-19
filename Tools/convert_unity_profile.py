"""Convert Unity uLipSync YAML profiles to the original portable JSON schema.

Usage: uv run --with pyyaml convert_unity_profile.py input.asset output.json
"""
import argparse
import json
from pathlib import Path

import yaml


def convert(source: Path, destination: Path) -> None:
    text = source.read_text(encoding="utf-8-sig")
    # Unity's tag directive is not part of the profile payload.
    text = "\n".join(line for line in text.splitlines() if not line.startswith(("%", "---")))
    root = yaml.safe_load(text)["MonoBehaviour"]
    keys = ("mfccNum", "mfccDataCount", "melFilterBankChannels", "targetSampleRate", "sampleCount", "useStandardization", "compareMethod", "mfccs")
    profile = {key: root[key] for key in keys}
    profile["useStandardization"] = bool(profile["useStandardization"])
    if profile["mfccNum"] != 12:
        raise ValueError("Only the upstream 12-coefficient profile format is supported")
    for phoneme in profile["mfccs"]:
        for sample in phoneme["mfccCalibrationDataList"]:
            if len(sample["array"]) != 12:
                raise ValueError(f"Invalid MFCC sample for {phoneme['name']}")
    destination.parent.mkdir(parents=True, exist_ok=True)
    destination.write_text(json.dumps(profile, ensure_ascii=False, indent=2, allow_nan=False) + "\n", encoding="utf-8")
    print(f"{source.name} -> {destination} ({len(profile['mfccs'])} phonemes)")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("destination", type=Path)
    args = parser.parse_args()
    convert(args.source, args.destination)
