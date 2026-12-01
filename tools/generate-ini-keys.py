#!/usr/bin/env python3
"""Writes core/model/IniKeys.cpp from ppuc's annotated INI reference.

ppuc's examples/ppuc-pinmame.ini is the authoritative list of ppuc.ini keys, each with the comment
that says what it does. The editor offers exactly those keys, with that comment as their help.
Run it when ppuc gains a key; ppuc_config_tests fails while the table and the reference differ
(StackGameTests.cpp), when ppuc is checked out beside this repository.

Usage: tools/generate-ini-keys.py ../ppuc/examples/ppuc-pinmame.ini > core/model/IniKeys.cpp
"""

import re
import sys

# Keys ppuc reads (src/ppuc.cpp) that its reference does not list, with config-tool's default and
# description. Remove an entry once the reference has the key: the tests then say so.
SUPPLEMENT = [
    ("Game", "Engine", "pinmame", "Text", ["pinmame", "script"],
     "The engine the game runs on: pinmame runs the ROM, script a game without one (game.yaml's "
     "emGame block and the Lua rules)."),
    ("Paths", "Rom", "", "Text", [], "Optional ROM override in the Paths section."),
    ("Runtime", "NoDisplay", "false", "Flag", [], "Run without any DMD or display output."),
    ("Runtime", "DebugSoundCommands", "false", "Flag", [],
     "Log the sound commands the game emits, which is how AltSound and PUP triggers are traced."),
    ("Runtime", "DebugAudio", "false", "Flag", [], "Enable audio mixer and output debug messages."),
    ("Runtime", "DebugSegments", "false", "Flag", [],
     "Enable alphanumeric segment display debug output."),
    ("Runtime", "SerumResolution", "0", "Integer", [],
     "Requested Serum output height in pixels: 0 lets the colorization decide, otherwise 32 or 64."),
    ("Runtime", "AltSoundMode", "0", "Integer", [],
     "AltSound playback mode passed to the plugin. 0 keeps the mode the sound pack itself "
     "specifies."),
    ("Runtime", "PluginDir", "", "Text", [], "Optional VPX plugin directory."),
    ("Runtime", "PUPFolder", "", "Text", [], "Optional PinUp Player folder containing pupvideos."),
    ("Runtime", "AltSoundFolder", "", "Text", [], "Optional AltSound folder or base folder."),
    ("Runtime", "BallTroughSwitch", "0", "Integer", [],
     "The ball-trough safety net: a switch that holds a found ball in the trough while the ROM "
     "does nothing. Unlike the ball search it fires no coils. 0 is off."),
    ("Runtime", "BallTroughGraceMs", "5000", "Integer", [],
     "How long a ball may sit on BallTroughSwitch before the safety net acts."),
]


def kind_of(section, key, example):
    if example in ("true", "false"):
        return "Flag"
    # libdmdutil's sections switch devices on with 1 and 0.
    if example in ("0", "1") and key in ("Enabled", "Debug") and section not in (
            "Speech", "VirtualDMD"):
        return "Bool01"
    if re.fullmatch(r"-?\d+", example):
        return "Integer"
    if re.fullmatch(r"-?\d+\.\d+", example):
        return "Decimal"
    return "Text"


def choices_of(description, example):
    # "Speech backend: auto, flite, espeak-ng" -- a list the example is one of.
    for line in reversed(description):
        match = re.search(r":\s*([\w.-]+(?:,\s*[\w.-]+)+)\s*$", line)
        if match:
            options = [option.strip() for option in match.group(1).split(",")]
            if example in options:
                return options
    return []


def cpp(text):
    return '"' + text.replace("\\", "\\\\").replace('"', '\\"') + '"'


def main():
    lines = open(sys.argv[1], encoding="utf-8").read().splitlines()
    sections = []  # (name, description)
    keys = []  # (section, key, example, kind, choices, description)
    section = None
    comment = []
    last_description = []
    section_intro = True
    for index, line in enumerate(lines):
        stripped = line.strip()
        header = re.fullmatch(r"\[([^\]]+)\]", stripped)
        if header:
            section = header.group(1)
            sections.append([section, ""])
            comment = []
            last_description = []
            section_intro = True
            continue
        if section is None:
            continue
        if not stripped:
            # A comment block after the header and before a blank line describes the section.
            if section_intro and comment:
                sections[-1][1] = " ".join(comment)
            section_intro = False
            comment = []
            last_description = []
            continue
        # A key shown commented out ("# CoinDoorButtons = 5, 6, 7, 8") stands on its own, a blank
        # line after it; "# Engine = script, where ..." inside a description is prose.
        commented_key = re.fullmatch(r"#\s*([A-Za-z][A-Za-z0-9]*)\s*=\s*(.*)", stripped)
        if commented_key and index + 1 < len(lines) and lines[index + 1].strip():
            commented_key = None
        if stripped.startswith("#") and not commented_key:
            comment.append(stripped.lstrip("#").strip())
            continue
        match = commented_key or re.fullmatch(r"([A-Za-z][A-Za-z0-9]*)\s*=\s*(.*)", stripped)
        if not match:
            continue
        section_intro = False
        description = comment if comment else last_description
        key, example = match.group(1), match.group(2).strip()
        keys.append((section, key, example, kind_of(section, key, example),
                     choices_of(description, example), " ".join(description), True))
        last_description = description
        comment = []

    for section, key, example, kind, choices, description in SUPPLEMENT:
        keys.append((section, key, example, kind, choices, description, False))

    out = []
    out.append('#include "model/IniKeys.h"')
    out.append("")
    out.append("namespace ppucconfig::model {")
    out.append("")
    out.append("// Generated by tools/generate-ini-keys.py from ppuc's examples/ppuc-pinmame.ini; do")
    out.append("// not edit by hand.")
    out.append("const std::vector<IniSection>& iniSections()")
    out.append("{")
    out.append("    static const std::vector<IniSection> sections = {")
    for name, description in sections:
        out.append(f"        {{{cpp(name)}, {cpp(description)}}},")
    out.append("    };")
    out.append("    return sections;")
    out.append("}")
    out.append("")
    out.append("const std::vector<IniKey>& iniKeys()")
    out.append("{")
    out.append("    static const std::vector<IniKey> keys = {")
    for section, key, example, kind, choices, description, documented in keys:
        options = "{" + ", ".join(cpp(c) for c in choices) + "}"
        out.append(f"        {{{cpp(section)}, {cpp(key)}, {cpp(example)}, IniKind::{kind}, "
                   f"{options},")
        out.append(f"         {cpp(description)}, {'true' if documented else 'false'}}},")
    out.append("    };")
    out.append("    return keys;")
    out.append("}")
    out.append("")
    out.append("} // namespace ppucconfig::model")
    print("\n".join(out))


if __name__ == "__main__":
    main()
