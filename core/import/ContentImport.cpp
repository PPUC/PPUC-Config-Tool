#include "import/ContentImport.h"


#include <algorithm>
#include <cctype>
#include <cstdio>
#include <map>
#include <tuple>
#include <cstring>
#include <memory>
#include <regex>
#include <set>

#include "edit/History.h"
#include "import/DrupalTerms.h"
#include "io/Json.h"
#include "io/Utf8Path.h"
#include "io/Yaml.h"
#include "model/BoardTypes.h"
#include "runtime/Packs.h"
#include "wizard/PlayfieldDiagram.h"
#include "runtime/RuntimePart.h"
#include "runtime/Variants.h"

namespace ppucconfig::dcd {

using model::Component;
using model::ComponentKind;
using model::Game;
using value::Value;

namespace {

// ---------------------------------------------------------------------------------------------
// Reading entities: every field is a list of items, a scalar field's item has "value".

const Value* items(const Value& entity, const std::string& field)
{
    const Value* list = entity.find(field);
    return list && list->isList() && !list->items().empty() ? list : nullptr;
}

const Value* firstItem(const Value& entity, const std::string& field)
{
    const Value* list = items(entity, field);
    return list ? &list->items().front() : nullptr;
}

const Value* scalar(const Value& entity, const std::string& field)
{
    const Value* item = firstItem(entity, field);
    const Value* value = item ? item->find("value") : nullptr;
    return value && value->isScalar() ? value : nullptr;
}

std::optional<int64_t> optionalInt(const Value& entity, const std::string& field)
{
    const Value* value = scalar(entity, field);
    return value ? value->toInteger() : std::nullopt;
}

// PHP's (int) of a field: 0 when it is empty.
int64_t intOf(const Value& entity, const std::string& field)
{
    return optionalInt(entity, field).value_or(0);
}

bool boolOf(const Value& entity, const std::string& field)
{
    const Value* value = scalar(entity, field);
    if (!value) {
        return false;
    }
    if (const std::optional<bool> flag = value->toBool()) {
        return *flag;
    }
    return value->toInteger().value_or(0) != 0;
}

std::string trimmed(const std::string& text)
{
    const std::size_t first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) {
        return {};
    }
    return text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
}

std::string textOf(const Value& entity, const std::string& field)
{
    const Value* value = scalar(entity, field);
    return value ? trimmed(value->text()) : std::string();
}

std::string uuidOf(const Value& entity)
{
    return textOf(entity, "uuid");
}

std::string titleOf(const Value& entity)
{
    return textOf(entity, "title");
}

bool isPublished(const Value& entity)
{
    const Value* value = scalar(entity, "status");
    return !value || value->toBool().value_or(true);
}

// The UUIDs an entity references in a field, from default_content_deploy's _embedded relations
// ("relation/node/pwm_device/field_i_o_board").
std::vector<std::string> refsOf(const Value& entity, const std::string& field)
{
    std::vector<std::string> uuids;
    const Value* embedded = entity.find("_embedded");
    if (!embedded || !embedded->isMap()) {
        return uuids;
    }
    const std::string suffix = "/" + field;
    for (const Value::Member& member : embedded->members()) {
        const std::string& name = member.first;
        if (name.size() < suffix.size() ||
            name.compare(name.size() - suffix.size(), suffix.size(), suffix) != 0) {
            continue;
        }
        for (const Value& target : member.second.items()) {
            const std::string uuid = uuidOf(target);
            if (!uuid.empty()) {
                uuids.push_back(uuid);
            }
        }
    }
    return uuids;
}

std::string firstRef(const Value& entity, const std::string& field)
{
    const std::vector<std::string> uuids = refsOf(entity, field);
    return uuids.empty() ? std::string() : uuids.front();
}

std::string termName(const Value& entity, const std::string& field)
{
    const DrupalTerm* term = drupalTerm(firstRef(entity, field));
    return term ? std::string(term->name) : std::string();
}

std::optional<int64_t> termNumber(const Value& entity, const std::string& field)
{
    const DrupalTerm* term = drupalTerm(firstRef(entity, field));
    if (!term || term->number < 0) {
        return std::nullopt;
    }
    return term->number;
}

std::optional<std::string> base64Decode(const std::string& text)
{
    static const std::string alphabet =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve(text.size() * 3 / 4);
    uint32_t buffer = 0;
    int bits = 0;
    for (const char c : text) {
        if (c == '=' || std::isspace(static_cast<unsigned char>(c))) {
            continue;
        }
        const std::size_t index = alphabet.find(c);
        if (index == std::string::npos) {
            return std::nullopt;
        }
        buffer = (buffer << 6) | static_cast<uint32_t>(index);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out += static_cast<char>((buffer >> bits) & 0xff);
        }
    }
    return out;
}

// The string value of `"<field>": [{"value": "..."}` in an entity's JSON text, unescaped; nothing
// when the field is not there. default_content_deploy writes every field that way.
std::optional<std::string> firstJsonValue(const std::string& text, const std::string& field)
{
    const std::size_t key = text.find("\"" + field + "\"");
    if (key == std::string::npos) {
        return std::nullopt;
    }
    std::size_t position = text.find("\"value\"", key);
    if (position == std::string::npos) {
        return std::nullopt;
    }
    position = text.find_first_not_of(" \t\r\n:", position + 7);
    if (position == std::string::npos || text[position] != '"') {
        return std::nullopt;
    }
    std::string value;
    for (std::size_t i = position + 1; i < text.size(); ++i) {
        const char c = text[i];
        if (c == '"') {
            return value;
        }
        if (c != '\\' || i + 1 >= text.size()) {
            value += c;
            continue;
        }
        const char escaped = text[++i];
        switch (escaped) {
        case 'n':
            value += '\n';
            break;
        case 't':
            value += '\t';
            break;
        case 'r':
            value += '\r';
            break;
        case 'b':
            value += '\b';
            break;
        case 'f':
            value += '\f';
            break;
        case 'u': {
            // A file name outside ASCII; as UTF-8 (no surrogate pairs in file names here).
            if (i + 4 >= text.size()) {
                return std::nullopt;
            }
            const unsigned code = static_cast<unsigned>(std::stoul(text.substr(i + 1, 4), nullptr, 16));
            i += 4;
            if (code < 0x80) {
                value += static_cast<char>(code);
            } else if (code < 0x800) {
                value += static_cast<char>(0xc0 | (code >> 6));
                value += static_cast<char>(0x80 | (code & 0x3f));
            } else {
                value += static_cast<char>(0xe0 | (code >> 12));
                value += static_cast<char>(0x80 | ((code >> 6) & 0x3f));
                value += static_cast<char>(0x80 | (code & 0x3f));
            }
            break;
        }
        default:
            // \" \\ and PHP's \/ stand for themselves.
            value += escaped;
        }
    }
    return std::nullopt;
}

// ---------------------------------------------------------------------------------------------
// The content folder.

struct Entity {
    Value data;
    std::string uuid;
    std::string bundle;
    int64_t id = 0;
};

class Content {
public:
    bool load(const std::filesystem::path& folder, text::Message* error)
    {
        m_folder = folder;
        if (!loadKind("node", "nid", m_nodes, error) || !loadKind("media", "mid", m_media, error)) {
            return false;
        }
        return true;
    }

    [[nodiscard]] const Entity* node(const std::string& uuid) const
    {
        const auto it = m_nodes.find(uuid);
        return it == m_nodes.end() ? nullptr : &it->second;
    }
    [[nodiscard]] const Entity* media(const std::string& uuid) const
    {
        const auto it = m_media.find(uuid);
        return it == m_media.end() ? nullptr : &it->second;
    }
    [[nodiscard]] const std::map<std::string, Entity>& nodes() const { return m_nodes; }

    // A file entity's name and its bytes, read when asked for. Only these two strings are
    // taken from the text: the bytes are one base64 string of up to tens of megabytes, which a
    // YAML parser takes minutes over.
    [[nodiscard]] std::optional<Value> file(const std::string& uuid) const
    {
        const std::optional<std::string> text =
            io::readTextFile(m_folder / "file" / io::pathFromUtf8(uuid + ".json"));
        if (!text) {
            return std::nullopt;
        }
        Value entity = Value::map();
        for (const char* field : {"filename", "data"}) {
            if (std::optional<std::string> value = firstJsonValue(*text, field)) {
                Value item = Value::map();
                item.set("value", Value::string(std::move(*value)));
                Value list = Value::list();
                list.push(std::move(item));
                entity.set(field, std::move(list));
            }
        }
        return entity;
    }

    // The nodes of a bundle that reference the target in the field, in node ID order.
    [[nodiscard]] std::vector<const Entity*> referencing(const std::string& bundle,
                                                         const std::string& field,
                                                         const std::string& target) const
    {
        std::vector<const Entity*> result;
        for (const auto& [uuid, entity] : m_nodes) {
            if (entity.bundle != bundle) {
                continue;
            }
            const std::vector<std::string> refs = refsOf(entity.data, field);
            if (std::find(refs.begin(), refs.end(), target) != refs.end()) {
                result.push_back(&entity);
            }
        }
        std::sort(result.begin(), result.end(),
                  [](const Entity* a, const Entity* b) { return a->id < b->id; });
        return result;
    }

private:
    bool loadKind(const std::string& kind, const std::string& idField,
                  std::map<std::string, Entity>& target, text::Message* error)
    {
        const std::filesystem::path folder = m_folder / kind;
        std::error_code code;
        if (!std::filesystem::is_directory(folder, code)) {
            if (kind == "node" && error) {
                *error =
                    text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "no node/ folder in %1"),
                                  m_folder.string());
            }
            return kind != "node";
        }
        for (const auto& entry : std::filesystem::directory_iterator(folder, code)) {
            if (entry.path().extension() != ".json") {
                continue;
            }
            io::YamlParseResult parsed = io::readYamlFile(entry.path());
            if (!parsed.error.empty() || !parsed.document.isMap()) {
                if (error) {
                    *error = parsed.error.empty()
                        ? text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "%1: not an entity"),
                                        entry.path().string())
                        : text::literal(parsed.error);
                }
                return false;
            }
            Entity entity;
            entity.uuid = uuidOf(parsed.document);
            const Value* type = firstItem(parsed.document, kind == "node" ? "type" : "bundle");
            const Value* targetId = type ? type->find("target_id") : nullptr;
            entity.bundle = targetId ? targetId->text() : std::string();
            entity.id = intOf(parsed.document, idField);
            entity.data = std::move(parsed.document);
            if (!entity.uuid.empty()) {
                target.emplace(entity.uuid, std::move(entity));
            }
        }
        return true;
    }

    std::filesystem::path m_folder;
    std::map<std::string, Entity> m_nodes;
    std::map<std::string, Entity> m_media;
};

// ---------------------------------------------------------------------------------------------
// config-tool's ppuc.ini: buildPpucIni() in GamesController.php, key by key.

enum class IniKind {
    // The field's value; a boolean field as "true"/"false".
    Value,
    // A boolean field as "1"/"0" (libdmdutil's sections).
    Bool01,
};

struct IniKey {
    const char* section;
    const char* key;
    const char* field;
    const char* fallback;
    IniKind kind = IniKind::Value;
};

// Sections in which a key with an empty value (Audio) or one that is empty or 0 (Attract) is left
// out, as config-tool does; every other key is written, empty or not.
const std::vector<IniKey>& iniKeys()
{
    static const std::vector<IniKey> keys = {
        {"Paths", "MusicGapMs", "field_ini_music_gap_ms", "2000"},
        {"Audio", "Volume", "field_ini_volume", "100"},
        {"Audio", "RomVolume", "field_ini_rom_volume", "100"},
        {"Audio", "SpeechVolume", "field_ini_speech_volume", "100"},
        {"Audio", "MusicVolume", "field_ini_music_volume", "100"},
        {"Audio", "MusicDuckPercent", "field_ini_music_duck_percent", ""},
        {"Audio", "SongSelect", "field_ini_song_select", ""},
        {"Attract", "SlideNextSwitch", "field_ini_slide_next_switch", "0"},
        {"Attract", "SlidePreviousSwitch", "field_ini_slide_prev_switch", "0"},
        {"Backbox", "Address", "field_ini_backbox_address", ""},
        {"Backbox", "Port", "field_ini_backbox_port", "6789"},
        {"Runtime", "NoSerial", "field_ini_no_serial", "false"},
        {"Runtime", "NoDisplay", "field_ini_no_display", "false"},
        {"Runtime", "NoSound", "field_ini_no_sound", "false"},
        {"Runtime", "NoTimeFence", "field_ini_no_time_fence", "false"},
        {"Runtime", "Debug", "field_ini_debug", "false"},
        {"Runtime", "DebugErrors", "field_ini_debug_errors", "false"},
        {"Runtime", "DebugSwitches", "field_ini_debug_switches", "false"},
        {"Runtime", "DebugCoils", "field_ini_debug_coils", "false"},
        {"Runtime", "DebugLamps", "field_ini_debug_lamps", "false"},
        {"Runtime", "DebugEffects", "field_ini_debug_effects", "false"},
        {"Runtime", "DebugSoundCommands", "field_ini_debug_sound_commands", "false"},
        {"Runtime", "DebugAudio", "field_ini_debug_audio", "false"},
        {"Runtime", "DebugSegments", "field_ini_debug_segments", "false"},
        {"Runtime", "Rules", "field_ini_runtime_rules", "false"},
        {"Runtime", "AltColor", "field_ini_alt_color", "false"},
        {"Runtime", "SerumTimeout", "field_ini_serum_timeout", "0"},
        {"Runtime", "SerumResolution", "field_ini_serum_resolution", "0"},
        {"Runtime", "SerumSkipFrames", "field_ini_serum_skip_frames", "0"},
        {"Runtime", "PUP", "field_ini_pup", "false"},
        {"Runtime", "AltSound", "field_ini_alt_sound", "false"},
        {"Runtime", "AltSoundMode", "field_ini_altsound_mode", "0"},
        {"Runtime", "B2S", "field_ini_b2s", "false"},
        {"Runtime", "B2SSegmentAngleDegrees", "field_ini_b2s_angle", "18.0"},
        {"Runtime", "B2SSegmentGlow", "field_ini_b2s_glow", "80.0"},
        {"Runtime", "B2SSegmentSmoothing", "field_ini_b2s_smoothing", "true"},
        {"Runtime", "PluginDir", "field_ini_plugin_dir", ""},
        {"Runtime", "ConsoleDisplay", "field_ini_console_display", "false"},
        {"Runtime", "DumpDisplay", "field_ini_dump_display", "false"},
        {"Runtime", "SkipBoards", "field_ini_skip_boards", ""},
        {"Runtime", "FirmwarePath", "field_ini_firmware_path", ""},
        {"Runtime", "AllowFirmwareUpdate", "field_ini_allow_fw_update", "false"},
        {"Runtime", "AllowDevFirmwareUpdate", "field_ini_allow_dev_fw_update", "false"},
        {"Runtime", "AllowFirmwareDowngrade", "field_ini_allow_fw_downgrade", "false"},
        {"Runtime", "AllowUnvalidatedFirmwareUpdate", "field_ini_allow_unvalidated_fw", "false"},
        {"Runtime", "SwitchReplyDelayUs", "field_ini_switch_reply_us", "0"},
        {"Runtime", "SwitchIdleRefreshPolls", "field_ini_switch_idle_refresh", "100"},
        {"Runtime", "SwitchRefreshIdleMs", "field_ini_switch_refresh_ms", "15000"},
        {"Runtime", "SwitchMinHoldMs", "field_ini_switch_min_hold_ms", "10"},
        {"Runtime", "OutputFrameIntervalMs", "field_ini_output_frame_ms", "4"},
        {"Runtime", "BallSearch", "field_ini_ball_search", "false"},
        {"Runtime", "BallSearchDelayMs", "field_ini_ball_search_delay", "15000"},
        {"Runtime", "BallSearchRoundDelayMs", "field_ini_ball_search_round", "5000"},
        {"Runtime", "BallTroughSwitch", "field_ini_ball_trough_switch", "0"},
        {"Runtime", "BallTroughGraceMs", "field_ini_ball_trough_grace", "5000"},
        {"Runtime", "CoilHoldFrames", "field_ini_coil_hold_frames", "3"},
        {"Runtime", "CloseCoinDoor", "field_ini_close_coin_door", "false"},
        {"Runtime", "HardReset", "field_ini_hard_reset", "false"},
        {"Runtime", "NvramSave", "field_ini_nvram_save", "true"},
        {"OutputFilters", "RoundedCorners", "field_ini_rounded_corners", "0"},
        {"ZeDMD", "Enabled", "field_ini_zedmd_enabled", "1", IniKind::Bool01},
        {"ZeDMD", "Device", "field_ini_zedmd_device", ""},
        {"ZeDMD", "Debug", "field_ini_zedmd_debug", "0", IniKind::Bool01},
        {"ZeDMD", "Brightness", "field_ini_zedmd_brightness", "-1"},
        {"ZeDMD-WiFi", "Enabled", "field_ini_zedmd_wifi_enabled", "0", IniKind::Bool01},
        {"ZeDMD-WiFi", "WiFiAddr", "field_ini_zedmd_wifi_addr", ""},
        {"ZeDMD-SPI", "Enabled", "field_ini_zedmd_spi_enabled", "0", IniKind::Bool01},
        {"ZeDMD-SPI", "Speed", "field_ini_zedmd_spi_speed", "72000000"},
        {"ZeDMD-SPI", "FramePause", "field_ini_zedmd_spi_pause", "2"},
        {"ZeDMD-SPI", "Width", "field_ini_zedmd_spi_width", "128"},
        {"ZeDMD-SPI", "Height", "field_ini_zedmd_spi_height", "32"},
        {"Pixelcade", "Enabled", "field_ini_pixelcade_enabled", "0", IniKind::Bool01},
        {"Pixelcade", "Device", "field_ini_pixelcade_device", ""},
        {"PIN2DMD", "Enabled", "field_ini_pin2dmd_enabled", "0", IniKind::Bool01},
        {"PinDMD3", "Enabled", "field_ini_pindmd3_enabled", "0", IniKind::Bool01},
        {"Speech", "Enabled", "field_ini_speech_enabled", "false"},
        {"Speech", "Greeting", "field_ini_speech_greeting", "false"},
        {"Speech", "Backend", "field_ini_speech_backend", "auto"},
        {"Speech", "Voice", "field_ini_speech_voice", ""},
        {"Speech", "Rate", "field_ini_speech_rate", ""},
        {"Speech", "Pitch", "field_ini_speech_pitch", ""},
        {"BenchTest", "SwitchTest", "field_ini_switch_test", "false"},
        {"BenchTest", "CoilTest", "field_ini_coil_test", "false"},
        {"BenchTest", "LampTest", "field_ini_lamp_test", "false"},
        {"BenchTest", "GITest", "field_ini_gi_test", "false"},
        {"BenchTest", "FlasherTest", "field_ini_flasher_test", "false"},
        {"BenchTest", "Interactive", "field_ini_interactive_test", "false"},
        {"BenchTest", "Number", "field_ini_test_number", "0"},
        {"Translite", "Window", "field_ini_translite_window", "false"},
        {"Translite", "Width", "field_ini_translite_width", "1920"},
        {"Translite", "Height", "field_ini_translite_height", "1080"},
        {"Translite", "Screen", "field_ini_translite_screen", "-1"},
        {"VirtualDMD", "Enabled", "field_ini_virtual_dmd", "false"},
        {"VirtualDMD", "HD", "field_ini_virtual_dmd_hd", "false"},
        {"VirtualDMD", "Window", "field_ini_virtual_dmd_window", "false"},
        {"VirtualDMD", "Width", "field_ini_virtual_dmd_width", "1920"},
        {"VirtualDMD", "Height", "field_ini_virtual_dmd_height", "480"},
        {"VirtualDMD", "Screen", "field_ini_virtual_dmd_screen", "-1"},
        {"VirtualDMD", "X", "field_ini_virtual_dmd_x", "0"},
        {"VirtualDMD", "Y", "field_ini_virtual_dmd_y", "0"},
        {"VirtualDMD", "Rotation", "field_ini_virtual_dmd_rotation", "0"},
        {"VirtualDMD", "Renderer", "field_ini_virtual_dmd_renderer", "dots"},
    };
    return keys;
}

// A settings field as config-tool's getIniFieldValue(): a flag as "true"/"false", anything else
// trimmed; empty when not set.
std::string iniFieldValue(const Value* settings, const char* field)
{
    if (!settings) {
        return {};
    }
    const Value* value = scalar(*settings, field);
    if (!value) {
        return {};
    }
    // JSON flags come as plain true/false; config-tool stored flags as booleans only.
    if (!value->isString()) {
        if (const std::optional<bool> flag = value->toBool()) {
            return *flag ? "true" : "false";
        }
    }
    return trimmed(value->text());
}

// ---------------------------------------------------------------------------------------------
// The import.

// The fields of each bundle the import carries over; anything else that has a value is reported.
const std::map<std::string, std::set<std::string>>& knownFields()
{
    static const std::set<std::string> device = {"field_cable_color_1", "field_cable_color_2",
                                                 "field_playfield_x", "field_playfield_y",
                                                 "field_game_role"};
    auto with = [](std::set<std::string> fields, const std::set<std::string>& more) {
        fields.insert(more.begin(), more.end());
        return fields;
    };
    static const std::map<std::string, std::set<std::string>> fields = {
        {"game",
         {"body", "field_platform", "field_coin_door_closed_switch", "field_game_on_solenoid",
          "field_board_flippers", "field_switch_groups", "field_switch_group_memberships",
          "field_coil_gi_mappings", "field_engine", "field_tilt_warnings",
          "field_tilt_debounce_ms", "field_tilt_blanking_ms", "field_tilt_gi_off",
          "field_tilt_ends_ball_only", "field_tilt_skip_bonus", "field_ball_save_enabled",
          "field_ball_save_seconds", "field_ball_save_start_on", "field_ball_save_max_ball",
          "field_em_balls_per_game", "field_em_ball_count", "field_em_max_players",
          "field_em_add_player_ball", "field_em_free_play", "field_em_credits_per_coin",
          "field_em_score_digits", "field_em_bonus_timeout_ms", "field_em_kick_pulse_ms",
          "field_em_trough_settle_ms", "field_em_replay_scores", "field_em_match_enabled",
          "field_wizard_source", "field_rom", "field_translite", "field_translite_in_game",
          "field_colorization", "field_music", "field_altsound", "field_pup_pack", "field_manual",
          "field_switch_locations", "field_lamp_locations", "field_solenoid_locations"}},
        {"i_o_board",
         {"field_game", "field_number", "field_io_board_type", "field_slow_switches",
          "field_first_in_chain", "field_virtual"}},
        {"switch",
         with({"field_i_o_board", "field_number", "field_pin", "field_debounce",
               "field_debounce_mode", "field_button"},
              device)},
        {"switch_matrix",
         {"field_i_o_board", "field_rows", "field_active_low", "field_pulse_time"}},
        {"switch_matrix_switch",
         with({"field_switch_matrix", "field_number", "field_position", "field_button"}, device)},
        {"lamp_matrix", {"field_i_o_board", "field_rows"}},
        {"lamp_matrix_lamp", {"field_lamp_matrix", "field_number", "field_position"}},
        {"pwm_device",
         with({"field_i_o_board", "field_number", "field_pin", "field_pwm_type", "field_power",
               "field_hold_power", "field_hold_power_activation_time", "field_min_pulse_time",
               "field_max_pulse_time", "field_fast_activation_switch", "field_stop_switches",
               "field_ball_search", "field_dual_winding", "field_hold_winding",
               "field_ignore_game_on", "field_rom_speed"},
              device)},
        {"pwm_effect",
         {"field_pwm_device", "field_machine_name", "field_pwm_effect", "field_duration",
          "field_frequency", "field_max_intensity", "field_min_intensity", "field_mode",
          "field_priority", "field_repeat", "field_trigger_source", "field_trigger_number",
          "field_trigger_value"}},
        {"addressable_leds",
         {"field_i_o_board", "field_pin", "field_led_type", "field_brightness",
          "field_amount_leds", "field_light_up", "field_after_glow", "field_segments"}},
        {"addressable_led",
         {"field_string", "field_number", "field_string_position", "field_role", "field_color",
          "field_white", "field_led_kind", "field_playfield_x", "field_playfield_y"}},
        {"led_effect",
         {"field_string", "field_machine_name", "field_effect", "field_color", "field_color_2",
          "field_color_3", "field_white", "field_white_2", "field_white_3", "field_duration",
          "field_speed", "field_segment", "field_reverse", "field_fade_rate", "field_gamma",
          "field_size", "field_mode", "field_priority", "field_repeat", "field_trigger_source",
          "field_trigger_number", "field_trigger_value"}},
        {"dip_switch", {"field_game", "field_number", "field_status"}},
        {"rule",
         {"field_game", "field_rules_lua", "field_rules_blocks", "field_rules_editor_mode",
          "field_weight", "field_enabled"}},
        {"slide",
         {"field_game", "field_image", "field_slide_text", "field_weight", "field_duration",
          "field_slide_markers"}},
    };
    return fields;
}

bool hasValue(const Value& field)
{
    if (!field.isList() || field.items().empty()) {
        return false;
    }
    const Value& item = field.items().front();
    const Value* value = item.find("value");
    if (value) {
        return value->isScalar() && !value->text().empty();
    }
    return true;
}

// A color field ("FFFFFF" or "#FFFFFF") with the white channel, as config-tool's
// formatLedColorForConfig(): WWRRGGBB for an LED type with white, RRGGBB otherwise.
std::string ledColor(const std::string& color, int64_t white, bool supportsWhite)
{
    static const std::regex pattern("^#?(?:([0-9a-fA-F]{2}))?([0-9a-fA-F]{2})([0-9a-fA-F]{2})"
                                    "([0-9a-fA-F]{2})$");
    std::smatch match;
    if (!std::regex_match(color, match, pattern)) {
        return color;
    }
    std::string text = match[2].str() + match[3].str() + match[4].str();
    if (supportsWhite) {
        char prefix[4];
        std::snprintf(prefix, sizeof(prefix), "%02X",
                      static_cast<unsigned>(std::clamp<int64_t>(white, 0, 255)));
        text = prefix + text;
    }
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return text;
}

std::optional<std::string> colorOf(const Value& entity, const std::string& field)
{
    const Value* item = firstItem(entity, field);
    const Value* color = item ? item->find("color") : nullptr;
    if (!color || !color->isScalar() || color->text().empty()) {
        return std::nullopt;
    }
    return color->text();
}

int64_t whiteOf(const Value& entity, const std::string& field)
{
    return std::clamp<int64_t>(intOf(entity, field), 0, 255);
}

// The lines of a free-text config field without comments and blank lines.
std::vector<std::string> configLines(const Value& entity, const std::string& field)
{
    std::vector<std::string> lines;
    const Value* value = scalar(entity, field);
    if (!value) {
        return lines;
    }
    std::string text = value->text();
    std::size_t start = 0;
    while (start <= text.size()) {
        std::size_t end = text.find_first_of("\r\n", start);
        std::string line = text.substr(start, end == std::string::npos ? std::string::npos
                                                                       : end - start);
        const std::size_t hash = line.find('#');
        if (hash != std::string::npos) {
            line = line.substr(0, hash);
        }
        line = trimmed(line);
        if (!line.empty()) {
            lines.push_back(line);
        }
        if (end == std::string::npos) {
            break;
        }
        start = end + 1;
    }
    return lines;
}

std::vector<int64_t> integerList(const std::string& text)
{
    std::vector<int64_t> numbers;
    static const std::regex separator("[\\s,]+");
    for (std::sregex_token_iterator it(text.begin(), text.end(), separator, -1), end; it != end;
         ++it) {
        const std::string part = *it;
        if (part.empty() || !std::all_of(part.begin(), part.end(),
                                         [](unsigned char c) { return std::isdigit(c) != 0; })) {
            continue;
        }
        const int64_t number = std::stoll(part);
        if (std::find(numbers.begin(), numbers.end(), number) == numbers.end()) {
            numbers.push_back(number);
        }
    }
    return numbers;
}

Value integers(const std::vector<int64_t>& numbers)
{
    Value list = Value::list();
    for (const int64_t number : numbers) {
        list.push(Value::integer(number));
    }
    return list;
}

// A slide's text as the machine draws it, as config-tool's slidePlainText(): line breaks for
// <br> and </p>, no markup, entities decoded, trimmed.
std::string slidePlainText(std::string text)
{
    for (const char* tag : {"<br />", "<br/>", "<br>", "</p>"}) {
        for (std::size_t pos; (pos = text.find(tag)) != std::string::npos;) {
            text.replace(pos, std::strlen(tag), "\n");
        }
    }
    std::string plain;
    bool inTag = false;
    for (const char c : text) {
        if (c == '<') {
            inTag = true;
        } else if (c == '>' && inTag) {
            inTag = false;
        } else if (!inTag) {
            plain += c;
        }
    }
    for (const auto& [entity, character] :
         {std::pair{"&nbsp;", " "}, std::pair{"&lt;", "<"}, std::pair{"&gt;", ">"},
          std::pair{"&quot;", "\""}, std::pair{"&#039;", "'"}, std::pair{"&#39;", "'"},
          std::pair{"&amp;", "&"}}) {
        for (std::size_t pos; (pos = plain.find(entity)) != std::string::npos;) {
            plain.replace(pos, std::strlen(entity), character);
        }
    }
    for (std::size_t pos; (pos = plain.find("\r\n")) != std::string::npos;) {
        plain.replace(pos, 2, "\n");
    }
    return trimmed(plain);
}

// A coordinate as config-tool rounds it: four places, no trailing zeros.
Value coordinate(double value)
{
    char text[32];
    std::snprintf(text, sizeof(text), "%.4f", value);
    std::string result = text;
    while (result.size() > 1 && result.back() == '0') {
        result.pop_back();
    }
    if (result.back() == '.') {
        result.pop_back();
    }
    return Value::plain(result);
}

// A slide's markers, validated as config-tool's parseSlideMarkers(): a position on the picture,
// a number, one of the eight pointers, where the arrow starts.
Value slideMarkers(const std::string& raw)
{
    Value markers = Value::list();
    const io::YamlParseResult parsed = io::parseYaml(raw);
    if (!parsed.error.empty() || !parsed.document.isList()) {
        return markers;
    }
    static const std::set<std::string> pointers = {"left",       "right",      "above",
                                                   "below",      "above-left", "above-right",
                                                   "below-left", "below-right"};
    const auto inside = [](const Value* value) -> std::optional<double> {
        const std::optional<double> number = value ? value->toDouble() : std::nullopt;
        return number && *number >= 0 && *number <= 1 ? number : std::nullopt;
    };
    for (const Value& entry : parsed.document.items()) {
        if (!entry.isMap()) {
            continue;
        }
        const std::optional<double> x = inside(entry.find("x"));
        const std::optional<double> y = inside(entry.find("y"));
        if (!x || !y) {
            continue;
        }
        Value marker = Value::map();
        marker.set("x", coordinate(*x));
        marker.set("y", coordinate(*y));
        if (const Value* number = entry.find("number"); number && number->toInteger()) {
            marker.set("number", Value::integer(*number->toInteger()));
        }
        if (const Value* pointer = entry.find("pointer");
            pointer && pointer->isScalar() && pointers.count(pointer->text())) {
            marker.set("pointer", Value::string(pointer->text()));
        }
        const std::optional<double> fromX = inside(entry.find("fromX"));
        const std::optional<double> fromY = inside(entry.find("fromY"));
        if (fromX && fromY) {
            marker.set("fromX", coordinate(*fromX));
            marker.set("fromY", coordinate(*fromY));
        }
        markers.push(std::move(marker));
    }
    return markers;
}

// What a slide's picture is called in the game folder, as config-tool's slideImageFilename():
// after the file, lower case, dashes; a number when the name is taken.
std::string slideImageFileName(const std::string& filename, const std::set<std::string>& used)
{
    const std::size_t dot = filename.rfind('.');
    std::string extension = dot == std::string::npos ? "png" : filename.substr(dot + 1);
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    std::string base;
    for (const char c : dot == std::string::npos ? filename : filename.substr(0, dot)) {
        const char lowered = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if ((lowered >= 'a' && lowered <= 'z') || (lowered >= '0' && lowered <= '9')) {
            base += lowered;
        } else if (base.empty() || base.back() != '-') {
            base += '-';
        }
    }
    while (!base.empty() && base.front() == '-') {
        base.erase(0, 1);
    }
    while (!base.empty() && base.back() == '-') {
        base.pop_back();
    }
    if (base.empty()) {
        base = "slide";
    }
    std::string name = base + "." + extension;
    for (int suffix = 2; used.count(name); ++suffix) {
        name = base + "-" + std::to_string(suffix) + "." + extension;
    }
    return name;
}

std::string sanitizedFileName(std::string name)
{
    // config-tool's sanitizeGeneratedFilename(): spaces become underscores.
    std::replace(name.begin(), name.end(), ' ', '_');
    return name;
}

class Importer {
public:
    Importer(const Content& content, const Entity& gameNode, ContentImportResult& result)
        : m_content(content),
          m_gameNode(gameNode),
          m_result(result)
    {
    }

    Game run()
    {
        m_game.game().id = m_gameNode.uuid;
        noteFields(m_gameNode);
        const Value& node = m_gameNode.data;
        Value& fields = m_game.game().fields;
        fields.set(runtime::kGameTitle, Value::string(titleOf(node)));
        if (const Value* body = scalar(node, "body"); body && !body->text().empty()) {
            // A formatted field: config-tool keeps it as HTML.
            if (std::string text = plainTextOfHtml(body->text()); !text.empty()) {
                fields.set("notes", Value::string(std::move(text)));
            }
        }
        if (const Value* wizard = scalar(node, "field_wizard_source");
            wizard && !wizard->text().empty()) {
            fields.set("wizardSource", Value::string(wizard->text()));
        }

        m_settings = findOne("ppuc_settings");
        if (m_settings) {
            noteSettings(*m_settings);
        }

        importBoards();
        importDipSwitches();
        importRules();
        importSlides();
        fields.set(runtime::kGameIoBoards, ioBoards());
        fields.set(runtime::kGameGameYaml, gameYaml());
        fields.set(runtime::kGameIni, ini());
        importMedia();
        reportLeftOut();
        reportUnknownFields();
        runtime::linkReferences(m_game);
        edit::addSegmentLeds(m_game);
        return std::move(m_game);
    }

private:
    struct RoleHolder {
        int64_t number = 0;
        std::string id;
        bool isSwitch = false;
    };

    void noteFields(const Entity& entity)
    {
        const auto known = knownFields().find(entity.bundle);
        for (const Value::Member& member : entity.data.members()) {
            const std::string& key = member.first;
            if ((key.rfind("field_", 0) != 0 && key != "body") || !hasValue(member.second)) {
                continue;
            }
            if (known == knownFields().end() || !known->second.count(key)) {
                ++m_unknownFields[entity.bundle + "." + key];
            }
        }
    }

    void noteSettings(const Entity& settings)
    {
        // The fields of the path settings of older layouts are known, and left behind: a
        // package's folders say where the files are (model::isObsoleteIniKey).
        std::set<std::string> known = {"field_game",
                                       "field_ini_game_rom",
                                       "field_ini_config_file",
                                       "field_ini_paths_rom",
                                       "field_ini_serial",
                                       "field_ini_pinmame_path",
                                       "field_ini_rules_path",
                                       "field_ini_music_files",
                                       "field_ini_translite",
                                       "field_ini_translite_attract",
                                       "field_ini_pup_folder",
                                       "field_ini_altsound_folder"};
        for (const IniKey& key : iniKeys()) {
            known.insert(key.field);
        }
        for (const Value::Member& member : settings.data.members()) {
            if (member.first.rfind("field_", 0) == 0 && hasValue(member.second) &&
                !known.count(member.first)) {
                ++m_unknownFields["ppuc_settings." + member.first];
            }
        }
    }

    const Entity* findOne(const std::string& bundle) const
    {
        const std::vector<const Entity*> found =
            m_content.referencing(bundle, "field_game", m_gameNode.uuid);
        return found.empty() ? nullptr : found.front();
    }

    void addAuthoring(Value& fields, const Value& node) const
    {
        // Both places: the second wire stays the second when the first has no color.
        const std::string first = textOf(node, "field_cable_color_1");
        const std::string second = textOf(node, "field_cable_color_2");
        if (!first.empty() || !second.empty()) {
            Value cables = Value::list();
            cables.push(Value::string(first));
            cables.push(Value::string(second));
            fields.set("cableColors", std::move(cables));
        }
        const Value* x = scalar(node, "field_playfield_x");
        const Value* y = scalar(node, "field_playfield_y");
        if (x && y) {
            Value position = Value::map();
            position.set("x", Value::plain(x->text()));
            position.set("y", Value::plain(y->text()));
            fields.set("playfield", std::move(position));
        }
    }

    static void setEnabled(Value& fields, const Value& node)
    {
        if (!isPublished(node)) {
            fields.set("enabled", Value::boolean(false));
        }
    }

    void noteRole(const Value& node, const std::string& id, bool isSwitch)
    {
        const std::string role = textOf(node, "field_game_role");
        const int64_t number = intOf(node, "field_number");
        // config-tool refuses number 0: it names nothing.
        if (role.empty() || number <= 0) {
            return;
        }
        m_roles[role].push_back({number, id, isSwitch});
    }

    std::optional<int64_t> gpio(const std::string& boardType, const Value& node,
                                const text::Message& what)
    {
        const int64_t pin = intOf(node, "field_pin");
        const std::optional<int> gpio =
            model::gpioOfConnector(boardType, static_cast<int>(pin));
        if (!gpio) {
            m_result.add(
                boardType.empty()
                    ? text::message(QT_TRANSLATE_NOOP(
                                        "ppucconfig::core",
                                        "%1 is on pin %2, which a board does not have; it has no "
                                        "port"),
                                    what, pin)
                    : text::message(
                          QT_TRANSLATE_NOOP("ppucconfig::core",
                                            "%1 is on pin %2, which a %3 does not have; it has no "
                                            "port"),
                          what, pin, boardType));
        }
        return gpio;
    }

    void importBoards()
    {
        std::vector<const Entity*> boards =
            m_content.referencing("i_o_board", "field_game", m_gameNode.uuid);
        std::stable_sort(boards.begin(), boards.end(), [](const Entity* a, const Entity* b) {
            return intOf(a->data, "field_number") < intOf(b->data, "field_number");
        });

        std::vector<std::pair<int64_t, Component>> switches;
        std::vector<std::pair<int64_t, Component>> outputs;
        std::vector<Component> rest;
        for (const Entity* board : boards) {
            noteFields(*board);
            const Value& node = board->data;
            const std::string type = termName(node, "field_io_board_type");
            Value fields = Value::map();
            fields.set("description", Value::string(titleOf(node)));
            fields.set("number", Value::integer(intOf(node, "field_number")));
            if (model::boardType(type) && !type.empty()) {
                fields.set("type", Value::plain(type));
            }
            for (const auto& [field, key] : {std::pair{"field_slow_switches", "slowSwitches"},
                                             std::pair{"field_first_in_chain", "firstInChain"},
                                             std::pair{"field_virtual", "virtual"}}) {
                if (boolOf(node, field)) {
                    fields.set(key, Value::boolean(true));
                }
            }
            setEnabled(fields, node);
            m_game.add(ComponentKind::Board, std::move(fields), board->uuid);

            for (const auto& [bundle, entities] :
                 std::map<std::string, std::vector<const Entity*>>{
                     {"switch", m_content.referencing("switch", "field_i_o_board", board->uuid)},
                     {"pwm_device",
                      m_content.referencing("pwm_device", "field_i_o_board", board->uuid)},
                     {"addressable_leds",
                      m_content.referencing("addressable_leds", "field_i_o_board", board->uuid)},
                     {"switch_matrix",
                      m_content.referencing("switch_matrix", "field_i_o_board", board->uuid)},
                     {"lamp_matrix",
                      m_content.referencing("lamp_matrix", "field_i_o_board", board->uuid)}}) {
                for (const Entity* device : entities) {
                    noteFields(*device);
                    if (bundle == "switch") {
                        switches.emplace_back(intOf(device->data, "field_number"),
                                              switchComponent(*device, board->uuid, type));
                    } else if (bundle == "pwm_device") {
                        outputs.emplace_back(intOf(device->data, "field_number"),
                                             outputComponent(*device, board->uuid, type));
                    } else if (bundle == "addressable_leds") {
                        importLedString(*device, board->uuid, type, rest);
                    } else if (bundle == "switch_matrix") {
                        importSwitchMatrix(*device, board->uuid, rest);
                    } else {
                        importLampMatrix(*device, board->uuid, rest);
                    }
                }
            }
        }
        // config-tool sorts switches and outputs by number across all boards.
        auto byNumber = [](const auto& a, const auto& b) { return a.first < b.first; };
        std::stable_sort(switches.begin(), switches.end(), byNumber);
        std::stable_sort(outputs.begin(), outputs.end(), byNumber);
        for (auto& [number, component] : switches) {
            m_game.components().push_back(std::move(component));
        }
        for (auto& [number, component] : outputs) {
            m_game.components().push_back(std::move(component));
        }
        for (Component& component : rest) {
            m_game.components().push_back(std::move(component));
        }
        // The output's effects come after it in the project; their place there does not matter.
        for (Component& component : m_effects) {
            m_game.components().push_back(std::move(component));
        }
    }

    Component switchComponent(const Entity& device, const std::string& boardId,
                              const std::string& boardType)
    {
        const Value& node = device.data;
        Value fields = Value::map();
        fields.set("description", Value::string(titleOf(node)));
        fields.set("number", Value::integer(intOf(node, "field_number")));
        fields.set("board", Value::string(boardId));
        if (const std::optional<int64_t> port =
                gpio(boardType, node,
                     text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "switch %1"),
                                   intOf(node, "field_number")))) {
            fields.set("port", Value::integer(*port));
        }
        fields.set("debounce", Value::integer(intOf(node, "field_debounce")));
        fields.set("debounceMode", Value::plain(termName(node, "field_debounce_mode") ==
                                                        "Fast Flip"
                                                    ? "fastFlip"
                                                    : "standard"));
        if (boolOf(node, "field_button")) {
            fields.set("button", Value::boolean(true));
        }
        addAuthoring(fields, node);
        setEnabled(fields, node);
        noteRole(node, device.uuid, true);
        Component component;
        component.kind = ComponentKind::Switch;
        component.id = device.uuid;
        component.fields = std::move(fields);
        return component;
    }

    static Value trigger(const Value& node)
    {
        const std::string source = textOf(node, "field_trigger_source");
        if (source.empty() || !optionalInt(node, "field_trigger_number")) {
            return {};
        }
        Value trigger = Value::map();
        trigger.set("source", Value::string(source));
        trigger.set("number", Value::integer(intOf(node, "field_trigger_number")));
        trigger.set("value", Value::integer(boolOf(node, "field_trigger_value") ? 1 : 0));
        return trigger;
    }

    Component outputComponent(const Entity& device, const std::string& boardId,
                              const std::string& boardType)
    {
        const Value& node = device.data;
        static const std::map<std::string, std::string> types = {
            {"Flasher", "flasher"}, {"Lamp", "lamp"}, {"Motor", "motor"}, {"Shaker", "shaker"}};
        const auto type = types.find(termName(node, "field_pwm_type"));
        Value fields = Value::map();
        fields.set("description", Value::string(titleOf(node)));
        fields.set("type", Value::plain(type == types.end() ? "coil" : type->second));
        fields.set("number", Value::integer(intOf(node, "field_number")));
        fields.set("board", Value::string(boardId));
        if (const std::optional<int64_t> port =
                gpio(boardType, node,
                     text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "output %1"),
                                   intOf(node, "field_number")))) {
            fields.set("port", Value::integer(*port));
        }
        for (const auto& [field, key] :
             {std::pair{"field_power", "power"}, std::pair{"field_hold_power", "holdPower"},
              std::pair{"field_hold_power_activation_time", "holdPowerActivationTime"},
              std::pair{"field_min_pulse_time", "minPulseTime"},
              std::pair{"field_max_pulse_time", "maxPulseTime"}}) {
            fields.set(key, Value::integer(intOf(node, field)));
        }
        const std::string fastFlip = firstRef(node, "field_fast_activation_switch");
        fields.set("fastFlipSwitch", m_content.node(fastFlip) ? Value::string(fastFlip)
                                                              : Value::integer(0));
        fields.set("effects", Value());
        for (const auto& [field, key] :
             {std::pair{"field_ball_search", "ballSearch"},
              std::pair{"field_dual_winding", "dualWinding"},
              std::pair{"field_hold_winding", "holdWinding"},
              std::pair{"field_ignore_game_on", "ignoreGameOn"},
              std::pair{"field_rom_speed", "romSpeed"}}) {
            if (boolOf(node, field)) {
                fields.set(key, Value::boolean(true));
            }
        }
        Value stops = Value::list();
        for (const std::string& stop : refsOf(node, "field_stop_switches")) {
            if (m_content.node(stop)) {
                stops.push(Value::string(stop));
            }
        }
        if (!stops.isEmpty()) {
            fields.set("stopSwitches", std::move(stops));
        }
        addAuthoring(fields, node);
        setEnabled(fields, node);
        noteRole(node, device.uuid, false);

        for (const Entity* effect :
             m_content.referencing("pwm_effect", "field_pwm_device", device.uuid)) {
            noteFields(*effect);
            const Value& e = effect->data;
            Value effectFields = Value::map();
            effectFields.set("output", Value::string(device.uuid));
            effectFields.set("name", Value::string(textOf(e, "field_machine_name")));
            effectFields.set("description", Value::string(titleOf(e)));
            effectFields.set("duration", Value::integer(intOf(e, "field_duration")));
            effectFields.set("effect",
                             Value::integer(termNumber(e, "field_pwm_effect").value_or(0)));
            effectFields.set("frequency", Value::integer(intOf(e, "field_frequency")));
            effectFields.set("maxIntensity", Value::integer(intOf(e, "field_max_intensity")));
            effectFields.set("minIntensity", Value::integer(intOf(e, "field_min_intensity")));
            effectFields.set("mode", Value::integer(intOf(e, "field_mode")));
            effectFields.set("priority", Value::integer(intOf(e, "field_priority")));
            effectFields.set("repeat", Value::integer(intOf(e, "field_repeat")));
            if (Value simple = trigger(e); !simple.isNull()) {
                effectFields.set("simpleTrigger", std::move(simple));
            }
            setEnabled(effectFields, e);
            m_effects.push_back(make(ComponentKind::PwmEffect, effect->uuid, std::move(effectFields)));
        }

        Component component;
        component.kind = ComponentKind::Output;
        component.id = device.uuid;
        component.fields = std::move(fields);
        return component;
    }

    static Component make(ComponentKind kind, const std::string& id, Value fields)
    {
        Component component;
        component.kind = kind;
        component.id = id;
        component.fields = std::move(fields);
        return component;
    }

    void importLedString(const Entity& device, const std::string& boardId,
                         const std::string& boardType, std::vector<Component>& out)
    {
        const Value& node = device.data;
        const std::string ledType = termName(node, "field_led_type");
        const bool white = ledType.find('W') != std::string::npos;
        Value fields = Value::map();
        fields.set("description", Value::string(titleOf(node)));
        fields.set("board", Value::string(boardId));
        if (const std::optional<int64_t> port =
                gpio(boardType, node,
                     text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "LED string %1"),
                                   titleOf(node)))) {
            fields.set("port", Value::integer(*port));
        }
        fields.set("ledType", Value::plain(ledType));
        fields.set("brightness", Value::integer(intOf(node, "field_brightness")));
        fields.set("amount", Value::integer(intOf(node, "field_amount_leds")));
        fields.set("lightUp", Value::integer(intOf(node, "field_light_up")));
        fields.set("afterGlow", Value::integer(intOf(node, "field_after_glow")));
        Value segments = Value::list();
        if (const Value* ranges = items(node, "field_segments")) {
            int64_t number = 1;
            for (const Value& range : ranges->items()) {
                Value segment = Value::map();
                segment.set("number", Value::integer(number++));
                segment.set("from", Value::integer(
                                        range.find("from") ? range.find("from")->toInteger().value_or(0)
                                                           : 0));
                segment.set("to", Value::integer(
                                      range.find("to") ? range.find("to")->toInteger().value_or(0) : 0));
                segments.push(std::move(segment));
            }
        }
        fields.set("segments", std::move(segments));
        for (const char* list : {"lamps", "flashers", "gi", "effects"}) {
            fields.set(list, Value());
        }
        setEnabled(fields, node);
        out.push_back(make(ComponentKind::LedString, device.uuid, std::move(fields)));

        // LEDs by number, as config-tool writes them.
        std::vector<const Entity*> leds =
            m_content.referencing("addressable_led", "field_string", device.uuid);
        std::stable_sort(leds.begin(), leds.end(), [](const Entity* a, const Entity* b) {
            return intOf(a->data, "field_number") < intOf(b->data, "field_number");
        });
        static const std::map<std::string, std::string> roles = {
            {"Lamp", "lamp"}, {"Flasher", "flasher"}, {"GI", "gi"}, {"Segment", "segment"}};
        for (const Entity* led : leds) {
            noteFields(*led);
            const Value& l = led->data;
            const auto role = roles.find(termName(l, "field_role"));
            Value ledFields = Value::map();
            ledFields.set("string", Value::string(device.uuid));
            ledFields.set("ledRole", Value::string(role == roles.end() ? "" : role->second));
            ledFields.set("description", Value::string(titleOf(l)));
            ledFields.set("number", Value::integer(intOf(l, "field_number")));
            ledFields.set("ledNumber", Value::integer(intOf(l, "field_string_position")));
            ledFields.set("color",
                          Value::string(ledColor(colorOf(l, "field_color").value_or(""),
                                                 whiteOf(l, "field_white"), white)));
            if (const std::string kind = termName(l, "field_led_kind"); !kind.empty()) {
                ledFields.set("ledKind", Value::string(kind));
            }
            addAuthoring(ledFields, l);
            setEnabled(ledFields, l);
            if (role == roles.end()) {
                m_result.add(
                    text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                    "LED %1 of %2 has no role; it is kept and not "
                                                    "written"),
                                  intOf(l, "field_number"), titleOf(node)));
            }
            out.push_back(make(ComponentKind::Led, led->uuid, std::move(ledFields)));
        }

        for (const Entity* effect :
             m_content.referencing("led_effect", "field_string", device.uuid)) {
            noteFields(*effect);
            const Value& e = effect->data;
            // config-tool's color slots: the first always, the second and third when set, the
            // trailing unset ones dropped.
            struct Slot {
                std::string color;
                int64_t white;
                bool present;
            };
            const std::optional<std::string> color2 = colorOf(e, "field_color_2");
            const std::optional<std::string> color3 = colorOf(e, "field_color_3");
            std::vector<Slot> slots = {
                {colorOf(e, "field_color").value_or("#000000"), whiteOf(e, "field_white"), true},
                {color2.value_or("#000000"), whiteOf(e, "field_white_2"),
                 color2.has_value() || whiteOf(e, "field_white_2") > 0},
                {color3.value_or("#000000"), whiteOf(e, "field_white_3"),
                 color3.has_value() || whiteOf(e, "field_white_3") > 0},
            };
            while (slots.size() > 1 && !slots.back().present) {
                slots.pop_back();
            }
            Value colors = Value::list();
            for (const Slot& slot : slots) {
                colors.push(Value::string(ledColor(slot.color, slot.white, white)));
            }
            Value effectFields = Value::map();
            effectFields.set("string", Value::string(device.uuid));
            effectFields.set("name", Value::string(textOf(e, "field_machine_name")));
            effectFields.set("description", Value::string(titleOf(e)));
            effectFields.set("colors", std::move(colors));
            effectFields.set("duration", Value::integer(intOf(e, "field_duration")));
            effectFields.set("effect", Value::integer(termNumber(e, "field_effect").value_or(0)));
            effectFields.set("reverse", Value::integer(boolOf(e, "field_reverse") ? 1 : 0));
            effectFields.set("segment", Value::integer(intOf(e, "field_segment")));
            effectFields.set("speed", Value::integer(intOf(e, "field_speed")));
            effectFields.set("mode", Value::integer(intOf(e, "field_mode")));
            effectFields.set("priority", Value::integer(intOf(e, "field_priority")));
            effectFields.set("repeat", Value::integer(intOf(e, "field_repeat")));
            if (const std::optional<int64_t> fade = optionalInt(e, "field_fade_rate")) {
                effectFields.set("fadeRate", Value::integer(*fade));
            }
            if (boolOf(e, "field_gamma")) {
                effectFields.set("gamma", Value::boolean(true));
            }
            if (const std::optional<int64_t> size = optionalInt(e, "field_size")) {
                effectFields.set("size", Value::integer(*size));
            }
            if (Value simple = trigger(e); !simple.isNull()) {
                effectFields.set("simpleTrigger", std::move(simple));
            }
            setEnabled(effectFields, e);
            out.push_back(make(ComponentKind::LedEffect, effect->uuid, std::move(effectFields)));
        }
    }

    void importSwitchMatrix(const Entity& device, const std::string& boardId,
                            std::vector<Component>& out)
    {
        const Value& node = device.data;
        Value fields = Value::map();
        fields.set("description", Value::string(titleOf(node)));
        fields.set("board", Value::string(boardId));
        fields.set("activeLow", Value::boolean(boolOf(node, "field_active_low")));
        fields.set("rows", Value::integer(intOf(node, "field_rows")));
        fields.set("switches", Value());
        if (const std::optional<int64_t> pulse = optionalInt(node, "field_pulse_time")) {
            fields.set("pulseTime", Value::integer(*pulse));
        }
        setEnabled(fields, node);
        out.push_back(make(ComponentKind::SwitchMatrix, device.uuid, std::move(fields)));

        std::vector<const Entity*> switches =
            m_content.referencing("switch_matrix_switch", "field_switch_matrix", device.uuid);
        std::stable_sort(switches.begin(), switches.end(), [](const Entity* a, const Entity* b) {
            const int64_t pa = intOf(a->data, "field_position");
            const int64_t pb = intOf(b->data, "field_position");
            return pa != pb ? pa < pb
                            : intOf(a->data, "field_number") < intOf(b->data, "field_number");
        });
        for (const Entity* entity : switches) {
            noteFields(*entity);
            const Value& s = entity->data;
            Value child = Value::map();
            child.set("matrix", Value::string(device.uuid));
            child.set("description", Value::string(titleOf(s)));
            child.set("number", Value::integer(intOf(s, "field_number")));
            child.set("board", Value());
            child.set("port", Value::integer(intOf(s, "field_position")));
            if (boolOf(s, "field_button")) {
                child.set("button", Value::boolean(true));
            }
            addAuthoring(child, s);
            setEnabled(child, s);
            noteRole(s, entity->uuid, true);
            out.push_back(make(ComponentKind::MatrixSwitch, entity->uuid, std::move(child)));
        }
    }

    void importLampMatrix(const Entity& device, const std::string& boardId,
                          std::vector<Component>& out)
    {
        const Value& node = device.data;
        Value fields = Value::map();
        fields.set("description", Value::string(titleOf(node)));
        fields.set("board", Value::string(boardId));
        fields.set("rows", Value::integer(intOf(node, "field_rows")));
        fields.set("lamps", Value());
        setEnabled(fields, node);
        out.push_back(make(ComponentKind::LampMatrix, device.uuid, std::move(fields)));

        std::vector<const Entity*> lamps =
            m_content.referencing("lamp_matrix_lamp", "field_lamp_matrix", device.uuid);
        std::stable_sort(lamps.begin(), lamps.end(), [](const Entity* a, const Entity* b) {
            const int64_t pa = intOf(a->data, "field_position");
            const int64_t pb = intOf(b->data, "field_position");
            return pa != pb ? pa < pb
                            : intOf(a->data, "field_number") < intOf(b->data, "field_number");
        });
        for (const Entity* entity : lamps) {
            noteFields(*entity);
            const Value& l = entity->data;
            Value child = Value::map();
            child.set("matrix", Value::string(device.uuid));
            child.set("description", Value::string(titleOf(l)));
            child.set("number", Value::integer(intOf(l, "field_number")));
            child.set("port", Value::integer(intOf(l, "field_position")));
            setEnabled(child, l);
            out.push_back(make(ComponentKind::MatrixLamp, entity->uuid, std::move(child)));
        }
    }

    void importDipSwitches()
    {
        std::vector<const Entity*> dips =
            m_content.referencing("dip_switch", "field_game", m_gameNode.uuid);
        std::stable_sort(dips.begin(), dips.end(), [](const Entity* a, const Entity* b) {
            return intOf(a->data, "field_number") < intOf(b->data, "field_number");
        });
        for (const Entity* dip : dips) {
            noteFields(*dip);
            Value fields = Value::map();
            fields.set("description", Value::string(titleOf(dip->data)));
            fields.set("number", Value::integer(intOf(dip->data, "field_number")));
            fields.set("on", Value::boolean(boolOf(dip->data, "field_status")));
            setEnabled(fields, dip->data);
            m_game.add(ComponentKind::DipSwitch, std::move(fields), dip->uuid);
        }
    }

    void importRules()
    {
        std::vector<const Entity*> rules =
            m_content.referencing("rule", "field_game", m_gameNode.uuid);
        std::stable_sort(rules.begin(), rules.end(), [](const Entity* a, const Entity* b) {
            const int64_t wa = intOf(a->data, "field_weight");
            const int64_t wb = intOf(b->data, "field_weight");
            return wa != wb ? wa < wb : titleOf(a->data) < titleOf(b->data);
        });
        for (const Entity* rule : rules) {
            noteFields(*rule);
            const Value& node = rule->data;
            Value fields = Value::map();
            fields.set("title", Value::string(titleOf(node)));
            fields.set("weight", Value::integer(intOf(node, "field_weight")));
            // An empty field_enabled is an enabled rule (ruleIsEnabled()).
            const Value* enabled = scalar(node, "field_enabled");
            fields.set("enabled",
                       Value::boolean(!enabled || enabled->toBool().value_or(true)));
            const std::string mode = textOf(node, "field_rules_editor_mode");
            fields.set("editorMode", Value::string(mode.empty() ? "blockly" : mode));
            Component& component = m_game.add(ComponentKind::Rule, std::move(fields), rule->uuid);
            if (const Value* lua = scalar(node, "field_rules_lua")) {
                component.attachments["lua"] = lua->text();
            }
            if (const Value* blocks = scalar(node, "field_rules_blocks");
                blocks && !blocks->text().empty()) {
                component.attachments["blockly.json"] = blocks->text();
            }
        }
    }

    // Every slide of the game, published or not (an unpublished one is a disabled slide), its
    // picture written once however many slides share it.
    void importSlides()
    {
        std::vector<const Entity*> slides =
            m_content.referencing("slide", "field_game", m_gameNode.uuid);
        std::stable_sort(slides.begin(), slides.end(), [](const Entity* a, const Entity* b) {
            const int64_t wa = intOf(a->data, "field_weight");
            const int64_t wb = intOf(b->data, "field_weight");
            return wa != wb ? wa < wb : titleOf(a->data) < titleOf(b->data);
        });
        std::map<std::string, std::string> written;
        std::set<std::string> used;
        for (const Entity* slide : slides) {
            noteFields(*slide);
            const Value& node = slide->data;
            Value fields = Value::map();
            fields.set("title", Value::string(titleOf(node)));
            fields.set("weight", Value::integer(intOf(node, "field_weight")));
            const Value* status = scalar(node, "status");
            if (status && !status->toBool().value_or(true)) {
                fields.set("enabled", Value::boolean(false));
            }
            if (const Value* text = scalar(node, "field_slide_text")) {
                if (const std::string plain = slidePlainText(text->text()); !plain.empty()) {
                    fields.set("text", Value::string(plain));
                }
            }
            if (const Value* duration = scalar(node, "field_duration");
                duration && duration->toInteger()) {
                fields.set("durationMs", Value::integer(*duration->toInteger()));
            }
            if (const Value* markers = scalar(node, "field_slide_markers")) {
                Value list = slideMarkers(slidePlainText(markers->text()));
                if (!list.items().empty()) {
                    fields.set("markers", std::move(list));
                }
            }
            for (const std::string& fileUuid : refsOf(node, "field_image")) {
                auto found = written.find(fileUuid);
                if (found == written.end()) {
                    const std::optional<Value> file = m_content.file(fileUuid);
                    const Value* data = file ? scalar(*file, "data") : nullptr;
                    std::optional<std::string> bytes = data ? base64Decode(data->text())
                                                            : std::nullopt;
                    if (!bytes) {
                        m_result.add(text::message(
                            QT_TRANSLATE_NOOP("ppucconfig::core",
                                              "slide %1: its picture is not in the content folder"),
                            titleOf(node)));
                        break;
                    }
                    const std::string name =
                        slideImageFileName(textOf(*file, "filename"), used);
                    used.insert(name);
                    model::Asset asset;
                    asset.path = std::string(runtime::kSlidesFolder) + "/" + name;
                    asset.bytes = std::make_shared<const std::string>(std::move(*bytes));
                    m_game.assets().push_back(std::move(asset));
                    found = written.emplace(fileUuid, name).first;
                }
                fields.set("image", Value::string(found->second));
                break;
            }
            m_game.add(ComponentKind::Slide, std::move(fields), slide->uuid);
        }
    }

    std::string iniValue(const char* field, const std::string& fallback = {}) const
    {
        const std::string value = iniFieldValue(m_settings ? &m_settings->data : nullptr, field);
        return value.empty() ? fallback : value;
    }

    // The ROM name, as config-tool's getGameRomName(): the settings' ROM, the first ROM file's
    // name, or the title; without ".zip", spaces as underscores.
    std::string romName() const
    {
        std::string rom = iniValue("field_ini_game_rom");
        if (rom.empty()) {
            for (const std::string& uuid : refsOf(m_gameNode.data, "field_rom")) {
                if (const std::optional<std::string> name = mediaFileName(uuid)) {
                    rom = *name;
                    const std::size_t dot = rom.rfind('.');
                    rom = dot == std::string::npos ? rom : rom.substr(0, dot);
                    break;
                }
            }
        }
        if (rom.empty()) {
            rom = titleOf(m_gameNode.data);
        }
        rom = trimmed(rom);
        if (rom.size() > 4 && rom.compare(rom.size() - 4, 4, ".zip") == 0) {
            rom = rom.substr(0, rom.size() - 4);
        }
        rom = sanitizedFileName(rom);
        return rom.empty() ? "rom" : rom;
    }

    Value ioBoards() const
    {
        const Value& node = m_gameNode.data;
        Value document = Value::map();
        document.set("rom", Value::plain("dummy"));
        document.set("serialPort", Value::string(iniValue("field_ini_serial", "dummy")));
        document.set("platform", Value::plain(termName(node, "field_platform")));
        document.set("coinDoorClosedSwitch",
                     Value::integer(intOf(node, "field_coin_door_closed_switch")));
        document.set("gameOnSolenoid", Value::integer(intOf(node, "field_game_on_solenoid")));
        if (boolOf(node, "field_board_flippers")) {
            document.set("boardFlippers", Value::boolean(true));
        }
        document.set("debug", Value::boolean(false));
        for (const char* section : {"boards", "dipSwitches", "switches", "ledStripes",
                                    "pwmOutput"}) {
            document.set(section, Value());
        }
        document.set("mechs", Value::map());

        // Switch groups: names on one field, memberships ("name: 1, 2") on another, as
        // config-tool's parseSwitchGroups(); "buttons" is ppuc's own.
        std::set<std::string> names;
        static const std::regex nameLine("^([A-Za-z][A-Za-z0-9_-]*).*");
        for (const std::string& line : configLines(node, "field_switch_groups")) {
            std::smatch match;
            if (std::regex_match(line, match, nameLine) && match[1] != "buttons") {
                names.insert(match[1]);
            }
        }
        std::vector<std::string> memberships = configLines(node, "field_switch_group_memberships");
        if (memberships.empty()) {
            memberships = configLines(node, "field_switch_groups");
        }
        Value groups = Value::map();
        static const std::regex memberLine("^([A-Za-z][A-Za-z0-9_-]*)\\s*[:=]\\s*(.*)$");
        for (const std::string& line : memberships) {
            std::smatch match;
            if (!std::regex_match(line, match, memberLine) || !names.count(match[1])) {
                continue;
            }
            const std::vector<int64_t> numbers = integerList(match[2]);
            if (!numbers.empty()) {
                Value group = Value::map();
                group.set("switches", integers(numbers));
                groups.set(match[1].str(), std::move(group));
            }
        }
        if (!groups.isEmpty()) {
            document.set("switchGroups", std::move(groups));
        }

        // "coil: gi, gi = on [/ off]", as config-tool's parseCoilGiMappings().
        Value mappings = Value::list();
        static const std::regex mappingLine(
            "^(\\d+)\\s*:\\s*([0-9,\\s]+)\\s*=\\s*(\\d+)(?:\\s*/\\s*(\\d+))?$");
        for (const std::string& line : configLines(node, "field_coil_gi_mappings")) {
            std::smatch match;
            if (!std::regex_match(line, match, mappingLine)) {
                m_result.add(text::message(
                    QT_TRANSLATE_NOOP("ppucconfig::core",
                                      "coil-GI mapping '%1' cannot be read; left out"),
                    line));
                continue;
            }
            const int64_t on = std::clamp<int64_t>(std::stoll(match[3]), 0, 8);
            const int64_t off =
                match[4].matched ? std::clamp<int64_t>(std::stoll(match[4]), 0, 8) : 0;
            for (const int64_t gi : integerList(match[2])) {
                if (gi < 1) {
                    continue;
                }
                Value mapping = Value::map();
                mapping.set("coil", Value::integer(std::stoll(match[1])));
                mapping.set("gi", Value::integer(gi));
                mapping.set("onBrightness", Value::integer(on));
                mapping.set("offBrightness", Value::integer(off));
                mappings.push(std::move(mapping));
            }
        }
        if (!mappings.isEmpty()) {
            document.set("coilGiMappings", std::move(mappings));
        }
        document.set("switchMatrix", Value());
        document.set("lampMatrix", Value());
        if (engine() == "gamecore") {
            document.set("engine", Value::plain("gamecore"));
        }
        return document;
    }

    std::string engine() const
    {
        return textOf(m_gameNode.data, "field_engine") == "gamecore" ? "gamecore" : "pinmame";
    }

    // The devices of a role, switches or not, in config-tool's export order, numbers unique.
    std::vector<const RoleHolder*> holders(const std::string& role, bool switches) const
    {
        std::vector<const RoleHolder*> result;
        std::set<int64_t> numbers;
        const auto it = m_roles.find(role);
        if (it == m_roles.end()) {
            return result;
        }
        for (const RoleHolder& holder : it->second) {
            if (holder.isSwitch == switches && numbers.insert(holder.number).second) {
                result.push_back(&holder);
            }
        }
        return result;
    }

    Value references(const std::string& role) const
    {
        Value list = Value::list();
        for (const RoleHolder* holder : holders(role, true)) {
            list.push(Value::string(holder->id));
        }
        return list;
    }

    // The single device of a role: the lowest number, as config-tool's roleNumber().
    const RoleHolder* single(const std::string& role, bool switches) const
    {
        const RoleHolder* lowest = nullptr;
        for (const RoleHolder* holder : holders(role, switches)) {
            if (!lowest || holder->number < lowest->number) {
                lowest = holder;
            }
        }
        return lowest;
    }

    int64_t gameInt(const char* field, int64_t fallback) const
    {
        return optionalInt(m_gameNode.data, field).value_or(fallback);
    }

    // config-tool's buildGameYaml(): tilt and ball save under both engines, emGame for a game
    // without a ROM. Switches and coils as references, lamps as numbers. config-tool collected
    // switch, coil and lamp roles in one list (so "tilt" gave both the tilt switches and the tilt
    // lamp); here switch roles come from switches and the others from outputs.
    Value gameYaml() const
    {
        const Value& node = m_gameNode.data;
        Value game = Value::map();
        auto lamp = [&](Value& block, const char* key, const char* role) {
            if (const RoleHolder* holder = single(role, false)) {
                block.set(key, Value::integer(holder->number));
            }
        };
        auto coil = [&](Value& block, const char* key, const char* role) {
            if (const RoleHolder* holder = single(role, false)) {
                block.set(key, Value::string(holder->id));
            }
        };
        auto oneSwitch = [&](Value& block, const char* key, const char* role) {
            if (const RoleHolder* holder = single(role, true)) {
                block.set(key, Value::string(holder->id));
            }
        };

        const Value tiltSwitches = references("tilt");
        const Value slamSwitches = references("slamTilt");
        if (!tiltSwitches.isEmpty() || !slamSwitches.isEmpty()) {
            Value tilt = Value::map();
            if (!tiltSwitches.isEmpty()) {
                tilt.set("switches", tiltSwitches);
            }
            if (!slamSwitches.isEmpty()) {
                tilt.set("slamSwitches", slamSwitches);
            }
            tilt.set("warnings", Value::integer(gameInt("field_tilt_warnings", 2)));
            tilt.set("debounceMs", Value::integer(gameInt("field_tilt_debounce_ms", 500)));
            tilt.set("warningBlankingMs", Value::integer(gameInt("field_tilt_blanking_ms", 2000)));
            lamp(tilt, "warningLamp", "tiltWarning");
            game.set("tilt", std::move(tilt));
        }

        const Value drain = references("trough");
        if (boolOf(node, "field_ball_save_enabled") && !drain.isEmpty() &&
            single("troughKick", false)) {
            Value save = Value::map();
            save.set("enabled", Value::boolean(true));
            save.set("seconds", Value::integer(gameInt("field_ball_save_seconds", 8)));
            const std::string startOn = textOf(node, "field_ball_save_start_on");
            save.set("startOn", Value::plain(startOn.empty() ? "shooterLane" : startOn));
            save.set("drainSwitches", drain);
            coil(save, "kickCoil", "troughKick");
            save.set("maxSavesPerBall", Value::integer(gameInt("field_ball_save_max_ball", 1)));
            oneSwitch(save, "shooterLaneSwitch", "shooterLane");
            if (Value playfield = references("playfield"); !playfield.isEmpty()) {
                save.set("playfieldSwitches", std::move(playfield));
            }
            lamp(save, "lamp", "ballSave");
            game.set("ballSave", std::move(save));
        } else if (boolOf(node, "field_ball_save_enabled")) {
            m_result.add(text::message(
                QT_TRANSLATE_NOOP("ppucconfig::core",
                                  "ball save is enabled, but no switch has the role "
                                  "'trough' or no coil 'troughKick'; as in config-tool, "
                                  "it is not written")));
        }

        if (engine() == "gamecore") {
            Value em = Value::map();
            em.set("enabled", Value::boolean(true));
            em.set("ballsPerGame", Value::integer(gameInt("field_em_balls_per_game", 3)));
            em.set("ballCount", Value::integer(gameInt("field_em_ball_count", 1)));
            em.set("maxPlayers", Value::integer(gameInt("field_em_max_players", 4)));
            em.set("addPlayerThroughBall", Value::integer(gameInt("field_em_add_player_ball", 1)));
            em.set("freePlay", Value::boolean(boolOf(node, "field_em_free_play")));
            em.set("creditsPerCoin", Value::integer(gameInt("field_em_credits_per_coin", 1)));
            em.set("scoreDigits", Value::integer(gameInt("field_em_score_digits", 6)));
            em.set("bonusTimeoutMs", Value::integer(gameInt("field_em_bonus_timeout_ms", 30000)));
            oneSwitch(em, "startSwitch", "start");
            oneSwitch(em, "serviceCreditSwitch", "serviceCredit");
            coil(em, "gameOnCoil", "gameOn");
            coil(em, "knockerCoil", "knocker");
            lamp(em, "gameOverLamp", "gameOver");
            lamp(em, "tiltLamp", "tilt");
            lamp(em, "ballInPlayLamp", "ballInPlay");
            lamp(em, "shootAgainLamp", "shootAgain");
            lamp(em, "matchLamp", "match");
            if (Value coins = references("coin"); !coins.isEmpty()) {
                em.set("coinSwitches", std::move(coins));
            }
            Value playerUp = Value::list();
            for (const RoleHolder* holder : holders("playerUp", false)) {
                playerUp.push(Value::integer(holder->number));
            }
            if (!playerUp.isEmpty()) {
                em.set("playerUpLamps", std::move(playerUp));
            }
            if (!drain.isEmpty()) {
                Value trough = Value::map();
                trough.set("switches", drain);
                if (const RoleHolder* kick = single("troughKick", false)) {
                    trough.set("kickCoil", Value::string(kick->id));
                } else {
                    trough.set("kickCoil", Value::integer(0));
                }
                trough.set("kickPulseMs", Value::integer(gameInt("field_em_kick_pulse_ms", 80)));
                trough.set("settleMs", Value::integer(gameInt("field_em_trough_settle_ms", 400)));
                em.set("trough", std::move(trough));
            }
            if (const RoleHolder* lane = single("shooterLane", true)) {
                Value shooterLane = Value::map();
                shooterLane.set("switch", Value::string(lane->id));
                em.set("shooterLane", std::move(shooterLane));
            }
            Value tilt = Value::map();
            tilt.set("giOff", Value::boolean(boolOf(node, "field_tilt_gi_off")));
            tilt.set("endsBallOnly", Value::boolean(boolOf(node, "field_tilt_ends_ball_only")));
            tilt.set("skipBonus", Value::boolean(boolOf(node, "field_tilt_skip_bonus")));
            oneSwitch(tilt, "inhibitSwitch", "tiltInhibit");
            em.set("tilt", std::move(tilt));
            std::vector<int64_t> thresholds;
            for (const std::string& line : configLines(node, "field_em_replay_scores")) {
                for (const int64_t score : integerList(line)) {
                    if (score > 0 &&
                        std::find(thresholds.begin(), thresholds.end(), score) ==
                            thresholds.end()) {
                        thresholds.push_back(score);
                    }
                }
            }
            if (!thresholds.empty()) {
                std::sort(thresholds.begin(), thresholds.end());
                Value replay = Value::map();
                replay.set("thresholds", integers(thresholds));
                replay.set("awardCredit", Value::boolean(true));
                em.set("replay", std::move(replay));
            }
            Value match = Value::map();
            match.set("enabled", Value::boolean(boolOf(node, "field_em_match_enabled")));
            em.set("match", std::move(match));
            game.set("emGame", std::move(em));
        }
        return game;
    }

    // ppuc.ini as config-tool wrote it: every key, with the exporter's defaults.
    Value ini() const
    {
        Value sections = Value::map();
        Value gameSection = Value::map();
        gameSection.set("Rom", Value::string(romName()));
        gameSection.set("Engine", Value::string(engine() == "gamecore" ? "script" : "pinmame"));
        sections.set("Game", std::move(gameSection));
        for (const IniKey& key : iniKeys()) {
            Value* section = sections.find(key.section);
            if (!section) {
                section = &sections.set(key.section, Value::map());
            }
            std::string value;
            if (key.kind == IniKind::Bool01) {
                value = !m_settings ? key.fallback
                                    : (iniFieldValue(&m_settings->data, key.field) == "true" ? "1"
                                                                                             : "0");
            } else {
                value = iniValue(key.field, key.fallback);
            }
            const std::string section_name = key.section;
            if ((section_name == "Audio" && value.empty()) ||
                (section_name == "Attract" && (value.empty() || value == "0"))) {
                continue;
            }
            section->set(key.key, Value::string(value));
        }
        return sections;
    }

    std::optional<std::string> mediaFileName(const std::string& mediaUuid) const
    {
        const Entity* media = m_content.media(mediaUuid);
        if (!media) {
            return std::nullopt;
        }
        const std::string fileUuid = mediaFileUuid(*media);
        const std::optional<Value> file = fileUuid.empty() ? std::nullopt
                                                           : m_content.file(fileUuid);
        if (!file) {
            return std::nullopt;
        }
        const std::string name = textOf(*file, "filename");
        return name.empty() ? std::nullopt : std::optional<std::string>(name);
    }

    static std::string mediaFileUuid(const Entity& media)
    {
        static const std::map<std::string, std::string> sourceFields = {
            {"altsound", "field_media_file_1"},     {"colorization", "field_media_file_1"},
            {"lamp_locations", "field_media_image_1"}, {"led_kind_image", "field_media_image"},
            {"manual", "field_media_file"},         {"music", "field_media_file_1"},
            {"pup_pack", "field_media_file_1"},     {"rom", "field_media_file_1"},
            {"solenoid_locations", "field_media_image_3"},
            {"switch_locations", "field_media_image_2"}, {"translite", "field_media_image"}};
        const auto field = sourceFields.find(media.bundle);
        return field == sourceFields.end() ? std::string() : firstRef(media.data, field->second);
    }

    // A media item's file as an asset at `path` (its own name when `path` ends in '/', or the
    // given base name with the file's extension when `baseName` is set).
    // Its path, or empty when it was left out.
    std::string addMediaAsset(const std::string& mediaUuid, const std::string& folder,
                              const std::string& baseName = {})
    {
        const Entity* media = m_content.media(mediaUuid);
        const std::string fileUuid = media ? mediaFileUuid(*media) : std::string();
        const std::optional<Value> file = fileUuid.empty() ? std::nullopt
                                                           : m_content.file(fileUuid);
        if (!file) {
            m_result.add(text::message(
                QT_TRANSLATE_NOOP(
                    "ppucconfig::core",
                    "a media file of the game is not in the content folder (%1); left out"),
                mediaUuid));
            return {};
        }
        const std::string filename = textOf(*file, "filename");
        const Value* data = scalar(*file, "data");
        std::optional<std::string> bytes = data ? base64Decode(data->text()) : std::nullopt;
        if (!bytes) {
            m_result.add(text::message(
                QT_TRANSLATE_NOOP("ppucconfig::core",
                                  "%1: the content export carries no data for it; left out"),
                filename));
            return {};
        }
        std::string name = filename;
        if (!baseName.empty()) {
            const std::size_t dot = filename.rfind('.');
            name = baseName + (dot == std::string::npos ? std::string() : filename.substr(dot));
        }
        model::Asset asset;
        asset.path = folder + sanitizedFileName(name);
        asset.bytes = std::make_shared<const std::string>(std::move(*bytes));
        // config-tool copied over an earlier file of the same name; so does the import.
        auto& assets = m_game.assets();
        assets.erase(std::remove_if(assets.begin(), assets.end(),
                                    [&](const model::Asset& a) { return a.path == asset.path; }),
                     assets.end());
        const std::string path = asset.path;
        assets.push_back(std::move(asset));
        return path;
    }

    // The files config-tool copied into a game folder (copyGameFolderAssets()).
    void importMedia()
    {
        const Value& node = m_gameNode.data;
        const std::string rom = romName();
        for (const std::string& uuid : refsOf(node, "field_rom")) {
            addMediaAsset(uuid, "pinmame/roms/");
        }
        for (const std::string& uuid : refsOf(node, "field_translite_in_game")) {
            addMediaAsset(uuid, "", "translite-on");
        }
        for (const std::string& uuid : refsOf(node, "field_translite")) {
            addMediaAsset(uuid, "", "translite-off");
        }
        for (const std::string& uuid : refsOf(node, "field_colorization")) {
            addMediaAsset(uuid, "pinmame/altcolor/" + rom + "/");
        }
        // With their titles and credits, as config-tool's writeMusicTrackInfo() wrote them.
        Value tracks = Value::list();
        for (const std::string& uuid : refsOf(node, "field_music")) {
            const std::string path = addMediaAsset(uuid, "music/");
            const Entity* media = m_content.media(uuid);
            if (path.empty() || !media) {
                continue;
            }
            Value track = Value::map();
            track.set("file", Value::string(path.substr(std::string("music/").size())));
            track.set("title", Value::string(textOf(media->data, "name")));
            std::string attribution = textOf(media->data, "field_attribution");
            for (std::size_t pos; (pos = attribution.find("\r\n")) != std::string::npos;) {
                attribution.replace(pos, 2, "\n");
            }
            for (std::size_t pos; (pos = attribution.find("\n\n")) != std::string::npos;) {
                attribution.replace(pos, 2, "\n");
            }
            if (!attribution.empty()) {
                track.set("attribution", Value::string(attribution));
            }
            tracks.push(std::move(track));
        }
        if (!tracks.items().empty()) {
            m_game.game().fields.set(runtime::kGameMusic, std::move(tracks));
        }
        // The packs, unpacked where config-tool's game folder had them.
        for (const auto& [field, kind, what] :
             {std::tuple{"field_altsound", runtime::PackKind::AltSound,
                         QT_TRANSLATE_NOOP("ppucconfig::core", "the AltSound pack")},
              std::tuple{"field_pup_pack", runtime::PackKind::Pup,
                         QT_TRANSLATE_NOOP("ppucconfig::core", "the PUP pack")}}) {
            for (const std::string& uuid : refsOf(node, field)) {
                const Entity* media = m_content.media(uuid);
                const std::string fileUuid = media ? mediaFileUuid(*media) : std::string();
                const std::optional<Value> file =
                    fileUuid.empty() ? std::nullopt : m_content.file(fileUuid);
                const Value* data = file ? scalar(*file, "data") : nullptr;
                const std::optional<std::string> bytes =
                    data ? base64Decode(data->text()) : std::nullopt;
                if (!bytes) {
                    m_result.add(text::message(
                        QT_TRANSLATE_NOOP(
                            "ppucconfig::core",
                            "%1: the content export carries no data for it; left out"),
                        text::message(what)));
                    continue;
                }
                runtime::PackResult pack = runtime::packFromBytes(kind, rom, *bytes);
                if (!pack.error.empty()) {
                    m_result.add(text::message(QT_TRANSLATE_NOOP("ppucconfig::core", "%1: %2"),
                                               text::message(what), std::move(pack.errorText)));
                    continue;
                }
                for (model::Asset& asset : pack.assets) {
                    m_game.assets().push_back(std::move(asset));
                }
            }
        }
        // Not the game folder's: the project's own media.
        const std::string media = model::kProjectMediaFolder;
        for (const std::string& uuid : refsOf(node, "field_manual")) {
            addMediaAsset(uuid, media + "manuals/");
        }
        for (const auto& [field, name] :
             {std::pair{"field_switch_locations", "switches"},
              std::pair{"field_lamp_locations", "lamps"},
              std::pair{"field_solenoid_locations", "solenoids"}}) {
            for (const std::string& uuid : refsOf(node, field)) {
                addMediaAsset(uuid, media + "locations/", name);
                // Where the playfield is on the page, as config-tool's wizard stored it with
                // the picture: positions are drawn on the page through these corners.
                const Entity* location = m_content.media(uuid);
                const Value* corners =
                    location ? scalar(location->data, "field_playfield_corners") : nullptr;
                if (corners && !corners->text().empty()) {
                    const io::YamlParseResult parsed = io::parseJson(corners->text());
                    std::string error;
                    const std::optional<wizard::Corners> read =
                        parsed.error.empty() ? wizard::cornersFromValue(parsed.document, &error)
                                             : std::nullopt;
                    if (read) {
                        wizard::setLocationCorners(m_game, name, *read);
                    } else {
                        m_result.add(text::message(
                            QT_TRANSLATE_NOOP("ppucconfig::core",
                                              "the corners of the %1 location picture "
                                              "cannot be read; left out"),
                            name));
                    }
                }
            }
        }
    }

    void reportLeftOut()
    {
    }

    void reportUnknownFields()
    {
        for (const auto& [field, count] : m_unknownFields) {
            m_result.add(
                text::message(QT_TRANSLATE_NOOP("ppucconfig::core",
                                                "%1 is set on %2 node(s) and not carried over"),
                              field, count));
        }
    }

    const Content& m_content;
    const Entity& m_gameNode;
    ContentImportResult& m_result;
    Game m_game;
    const Entity* m_settings = nullptr;
    std::vector<Component> m_effects;
    std::map<std::string, std::vector<RoleHolder>> m_roles;
    std::map<std::string, int> m_unknownFields;
};

} // namespace

bool isContentFolder(const std::filesystem::path& folder)
{
    std::error_code code;
    if (!std::filesystem::is_directory(folder / "node", code)) {
        return false;
    }
    for (const auto& entry : std::filesystem::directory_iterator(folder / "node", code)) {
        if (entry.path().extension() == ".json") {
            return true;
        }
    }
    return false;
}

std::vector<ContentGame> listContentGames(const std::filesystem::path& folder, std::string* error,
                                          text::Message* errorText)
{
    Content content;
    std::vector<ContentGame> games;
    text::Message why;
    if (!content.load(folder, &why)) {
        if (error) {
            *error = text::render(why);
        }
        if (errorText) {
            *errorText = std::move(why);
        }
        return games;
    }
    for (const auto& [uuid, entity] : content.nodes()) {
        if (entity.bundle == "game") {
            games.push_back({uuid, titleOf(entity.data)});
        }
    }
    return games;
}

ContentImportResult importContent(const std::filesystem::path& folder, const std::string& game)
{
    ContentImportResult result;
    Content content;
    text::Message error;
    if (!content.load(folder, &error)) {
        result.add(std::move(error));
        return result;
    }
    std::vector<const Entity*> candidates;
    for (const auto& [uuid, entity] : content.nodes()) {
        if (entity.bundle == "game" &&
            (game.empty() || uuid == game || titleOf(entity.data) == game)) {
            candidates.push_back(&entity);
        }
    }
    if (candidates.size() != 1) {
        std::string names;
        for (const auto& [uuid, entity] : content.nodes()) {
            if (entity.bundle == "game") {
                names += "\n  " + titleOf(entity.data) + " (" + uuid + ")";
            }
        }
        const char* pattern = !candidates.empty()
            ? QT_TRANSLATE_NOOP("ppucconfig::core",
                                "more than one game; choose one by title or UUID in %2:%3")
            : game.empty() ? QT_TRANSLATE_NOOP("ppucconfig::core", "no game in %2:%3")
                           : QT_TRANSLATE_NOOP("ppucconfig::core", "no game '%1' in %2:%3");
        result.add(text::message(pattern, game, folder.string(),
                                 names.empty()
                                     ? text::message(QT_TRANSLATE_NOOP("ppucconfig::core", " none"))
                                     : text::literal(names)));
        return result;
    }
    Importer importer(content, *candidates.front(), result);
    result.game = importer.run();
    // config-tool's game is one game: the machine and its one variant (runtime/Variants.h).
    runtime::ensureVariant(*result.game);
    for (text::Message& message : runtime::dropObsoleteIniKeys(*result.game)) {
        result.add(std::move(message));
    }
    return result;
}

std::string plainTextOfHtml(std::string_view html)
{
    auto lower = [](std::string_view text) {
        std::string result(text);
        std::transform(result.begin(), result.end(), result.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return result;
    };
    // Tags out: the ones that end a line leave a line break, a list item its dash.
    std::string text;
    for (std::size_t i = 0; i < html.size();) {
        if (html[i] != '<') {
            if (html[i] != '\r') {
                text += html[i];
            }
            ++i;
            continue;
        }
        const std::size_t end = html.find('>', i);
        if (end == std::string_view::npos) {
            text.append(html.substr(i));
            break;
        }
        std::string tag = lower(html.substr(i + 1, end - i - 1));
        const bool closing = !tag.empty() && tag.front() == '/';
        const std::size_t nameStart = closing ? 1 : 0;
        std::size_t nameEnd = nameStart;
        while (nameEnd < tag.size() && std::isalnum(static_cast<unsigned char>(tag[nameEnd]))) {
            ++nameEnd;
        }
        const std::string name = tag.substr(nameStart, nameEnd - nameStart);
        const bool block = name == "p" || name == "div" || name == "li" || name == "ul" ||
                           name == "ol" || name == "tr" || name == "blockquote" ||
                           (name.size() == 2 && name[0] == 'h' && std::isdigit(static_cast<unsigned char>(name[1])));
        if (name == "br" || (block && closing)) {
            text += '\n';
        } else if (name == "li" && !closing) {
            text += "\n- ";
        } else if (block) {
            text += '\n';
        }
        i = end + 1;
    }

    // Entities.
    static const std::pair<const char*, const char*> kNamed[] = {
        {"amp", "&"}, {"lt", "<"}, {"gt", ">"}, {"quot", "\""}, {"apos", "'"}, {"nbsp", " "},
        {"ndash", "\u2013"}, {"mdash", "\u2014"}, {"hellip", "\u2026"}, {"auml", "\u00e4"},
        {"ouml", "\u00f6"}, {"uuml", "\u00fc"}, {"Auml", "\u00c4"}, {"Ouml", "\u00d6"},
        {"Uuml", "\u00dc"}, {"szlig", "\u00df"}, {"euro", "\u20ac"}};
    auto utf8 = [](uint32_t code) {
        std::string out;
        if (code < 0x80) {
            out += static_cast<char>(code);
        } else if (code < 0x800) {
            out += static_cast<char>(0xc0 | (code >> 6));
            out += static_cast<char>(0x80 | (code & 0x3f));
        } else if (code < 0x10000) {
            out += static_cast<char>(0xe0 | (code >> 12));
            out += static_cast<char>(0x80 | ((code >> 6) & 0x3f));
            out += static_cast<char>(0x80 | (code & 0x3f));
        } else {
            out += static_cast<char>(0xf0 | (code >> 18));
            out += static_cast<char>(0x80 | ((code >> 12) & 0x3f));
            out += static_cast<char>(0x80 | ((code >> 6) & 0x3f));
            out += static_cast<char>(0x80 | (code & 0x3f));
        }
        return out;
    };
    std::string decoded;
    for (std::size_t i = 0; i < text.size();) {
        const std::size_t semicolon = text[i] == '&' ? text.find(';', i) : std::string::npos;
        if (semicolon == std::string::npos || semicolon - i > 10) {
            decoded += text[i++];
            continue;
        }
        const std::string entity = text.substr(i + 1, semicolon - i - 1);
        std::optional<std::string> replacement;
        if (!entity.empty() && entity[0] == '#') {
            const bool hex = entity.size() > 1 && (entity[1] == 'x' || entity[1] == 'X');
            const std::string digits = entity.substr(hex ? 2 : 1);
            char* stop = nullptr;
            const unsigned long code = std::strtoul(digits.c_str(), &stop, hex ? 16 : 10);
            if (!digits.empty() && stop && *stop == '\0' && code > 0 && code < 0x110000) {
                replacement = code == 0xa0 ? std::string(" ") : utf8(static_cast<uint32_t>(code));
            }
        } else {
            for (const auto& [name, value] : kNamed) {
                if (entity == name) {
                    replacement = value;
                    break;
                }
            }
        }
        if (replacement) {
            decoded += *replacement;
            i = semicolon + 1;
        } else {
            decoded += text[i++];
        }
    }

    // Lines trimmed, a paragraph a line, no empty ones.
    std::string result;
    std::size_t start = 0;
    while (start <= decoded.size()) {
        std::size_t newline = decoded.find('\n', start);
        if (newline == std::string::npos) {
            newline = decoded.size();
        }
        std::string line = decoded.substr(start, newline - start);
        const std::size_t first = line.find_first_not_of(" \t");
        const std::size_t last = line.find_last_not_of(" \t");
        line = first == std::string::npos ? std::string() : line.substr(first, last - first + 1);
        if (!line.empty()) {
            if (!result.empty()) {
                result += '\n';
            }
            result += line;
        }
        start = newline + 1;
    }
    return result;
}

} // namespace ppucconfig::dcd
