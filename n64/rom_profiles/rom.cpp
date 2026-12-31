#include "rom.hpp"
#include <bit>
#include <utility>

namespace ozld::n64 {

const char* name(ByteOrder order) {
    switch (order) {
    case ByteOrder::Z64: return "z64 (big-endian)";
    case ByteOrder::V64: return "v64 (octets permutés)";
    case ByteOrder::N64: return "n64 (little-endian)";
    default: return "inconnu";
    }
}

ByteOrder detect_byte_order(ByteView d) {
    if (d.size() < 0x1000) return ByteOrder::Unknown;
    switch (be32(d.data())) {
    case 0x80371240: return ByteOrder::Z64;
    case 0x37804012: return ByteOrder::V64;
    case 0x40123780: return ByteOrder::N64;
    default: return ByteOrder::Unknown;
    }
}

Bytes to_z64(Bytes d, ByteOrder from) {
    if (from == ByteOrder::V64)
        for (size_t i = 0; i + 1 < d.size(); i += 2) std::swap(d[i], d[i + 1]);
    if (from == ByteOrder::N64)
        for (size_t i = 0; i + 3 < d.size(); i += 4) std::swap(d[i], d[i + 3]), std::swap(d[i + 1], d[i + 2]);
    return d;
}

static std::string text(ByteView d, size_t at, size_t n) {
    std::string s;
    for (size_t i = 0; i < n; i++) s += d[at + i] >= 0x20 && d[at + i] < 0x7F ? char(d[at + i]) : ' ';
    while (!s.empty() && s.back() == ' ') s.pop_back();
    return s;
}

Header read_header(ByteView d) { return {be32(&d[0x10]), be32(&d[0x14]), text(d, 0x20, 20), text(d, 0x3B, 4), d[0x3F]}; }

std::optional<Crc> crc_6105(ByteView d) {
    if (d.size() < 0x101000) return std::nullopt;
    const uint32_t seed = 0xDF26F436;
    uint32_t t1 = seed, t2 = seed, t3 = seed, t4 = seed, t5 = seed, t6 = seed;
    for (uint32_t i = 0; i < 0x100000; i += 4) {
        uint32_t w = be32(&d[0x1000 + i]);
        if (t6 + w < t6) t4++;
        t6 += w;
        t3 ^= w;
        uint32_t r = std::rotl(w, int(w & 31));
        t5 += r;
        t2 ^= t2 > w ? r : t6 ^ w;
        t1 += be32(&d[0x750 + (i & 0xFF)]) ^ w;
    }
    return Crc{t6 ^ t4 ^ t3, t5 ^ t2 ^ t1};
}

// Empreintes et adresses : faits publiés par ZeldaRET (tableau des versions, baseroms/*/config.yml, segments.csv)
// et par Shipwright (docs/supportedHashes.json), revérifiés par nos tests pour les profils pris en charge.
// boot est identique dans les deux révisions PAL.
static const CodeSegment kN64dd10 = {"n64dd", 29, 0x801C4EC0, 0x801D0E10}, kN64dd11 = {"n64dd", 29, 0x801C4F00, 0x801D0E50};
static const System kPalSystem = {.entry = 0x80000498, .stack = 0x80007740, .destroy_thread = 0x80002EE0, .send_message = 0x80001F80,
      .run_queue = 0x80006858, .running_thread = 0x80006860, .event_table = 0x8000A410,
      .final_rom = 0x80008F90, .clock_rate = 0x80006870, .vi_clock = 0x80006878,
      .vi_contexts = 0x800068E0, .vi_current = 0x80006940, .vi_next = 0x80006944, .vi_mode = 0x800067D0, .vi_extend = 0x80006A6C,
      .pi_table = 0x800068AC, .cart = {0x800069F0, 0x8000A4D0}, .drive = {0x800067A0, 0x80008EF0}};
static const System kGameCubeSystem = {.entry = 0x80000498, .stack = 0x80006F60, .destroy_thread = 0x80002D00, .send_message = 0x80001A20,
      .run_queue = 0x800061F8, .running_thread = 0x80006200, .event_table = 0x80009C30,
      .final_rom = 0x800087B0, .clock_rate = 0x800061A0, .vi_clock = 0x800061A8,
      .vi_contexts = 0x80006300, .vi_current = 0x80006360, .vi_next = 0x80006364, .vi_mode = 0x80006150, .vi_extend = 0x8000639C,
      .pi_table = 0x8000622C, .cart = {0x80006370, 0x80009CF0}, .drive = {0x80006120, 0x80008710}};

static const System kNtscUS12System = {.entry = 0x80000498, .stack = 0x80007750, .destroy_thread = 0x80002F30, .send_message = 0x80001FD0, .run_queue = 0x800068B8,
      .running_thread = 0x800068C0, .event_table = 0x8000A420, .final_rom = 0x80008FA0, .clock_rate = 0x800068D0,
      .vi_clock = 0x800068D8, .vi_contexts = 0x800069E0, .vi_current = 0x80006A40, .vi_next = 0x80006A44, .vi_mode = 0x80006940,
      .vi_extend = 0x80006A7C, .pi_table = 0x8000690C, .cart = {0x80006A50, 0x8000A4E0}, .drive = {0x80006800, 0x80008F00}};
static const System kNtscJP10System = {.entry = 0x80000498, .stack = 0x80007220, .destroy_thread = 0x80002D70, .send_message = 0x80001E20, .run_queue = 0x80006338,
      .running_thread = 0x80006340, .event_table = 0x80009DE0, .final_rom = 0x80008960, .clock_rate = 0x80006350,
      .vi_clock = 0x80006358, .vi_contexts = 0x80006460, .vi_current = 0x800064C0, .vi_next = 0x800064C4, .vi_mode = 0x800063C0,
      .vi_extend = 0x8000654C, .pi_table = 0x8000638C, .cart = {0x80006520, 0x80009EA0}, .drive = {0x800062D0, 0x800088C0}};

const Game kOcarina = {"Ocarina of Time", false, 0x224, "ZELDAZ", 0xAF}, kMajora = {"Majora's Mask", true, 0x304, "ZELDA3", 0xB7};

static const System kMajora10System = {.entry = 0x80080060, .stack = 0x8009A040, .destroy_thread = 0x800894D0, .send_message = 0x80087B70,
      .run_queue = 0x80097EC8, .running_thread = 0x80097ED0, .event_table = 0x8009E660,
      .final_rom = 0x8009D0C0, .clock_rate = 0x80097F00, .vi_clock = 0x80097F08,
      .vi_contexts = 0x80098110, .vi_current = 0x80098170, .vi_next = 0x80098174, .vi_mode = 0x80097640, .vi_extend = 0x8009827C,
      .pi_table = 0x80097F3C, .cart = {0x800981D0, 0x8009E760}};

static const System kMajora11System = {.entry = 0x80080060, .stack = 0x8009A2C0, .destroy_thread = 0x80089610, .send_message = 0x80087CB0,
      .run_queue = 0x80098008, .running_thread = 0x80098010, .event_table = 0x8009E8E0,
      .final_rom = 0x8009D340, .clock_rate = 0x80098040, .vi_clock = 0x80098048,
      .vi_contexts = 0x80098250, .vi_current = 0x800982B0, .vi_next = 0x800982B4, .vi_mode = 0x80097780, .vi_extend = 0x800983BC,
      .pi_table = 0x8009807C, .cart = {0x80098310, 0x8009E9E0}};

static const System kMajoraGcSystem = {.entry = 0x80080060, .stack = 0x8009A880, .destroy_thread = 0x80089AD0, .send_message = 0x80088160,
      .run_queue = 0x800984D8, .running_thread = 0x800984E0, .event_table = 0x8009EED0,
      .final_rom = 0x8009D930, .clock_rate = 0x80098510, .vi_clock = 0x80098518,
      .vi_contexts = 0x80098720, .vi_current = 0x80098780, .vi_next = 0x80098784, .vi_mode = 0x80097C50, .vi_extend = 0x8009888C,
      .pi_table = 0x8009854C, .cart = {0x800987E0, 0x8009EFD0}};

static const System kMajoraUsSystem = {.entry = 0x80080060, .stack = 0x80099EF0, .destroy_thread = 0x80089470, .send_message = 0x80087B10,
      .run_queue = 0x80097E18, .running_thread = 0x80097E20, .event_table = 0x8009E510,
      .final_rom = 0x8009CF70, .clock_rate = 0x80097E50, .vi_clock = 0x80097E58,
      .vi_contexts = 0x80098060, .vi_current = 0x800980C0, .vi_next = 0x800980C4, .vi_mode = 0x80097590, .vi_extend = 0x8009817C,
      .pi_table = 0x80097E8C, .cart = {0x800980D0, 0x8009E610}};

static const System kMajoraJpSystem = {.entry = 0x80080060, .stack = 0x8009BB00, .destroy_thread = 0x8008A410, .send_message = 0x80088AB0,
      .run_queue = 0x80098E48, .running_thread = 0x80098E50, .event_table = 0x800A0110,
      .final_rom = 0x8009EB70, .clock_rate = 0x80098E80, .vi_clock = 0x80098E88,
      .vi_contexts = 0x80099090, .vi_current = 0x800990F0, .vi_next = 0x800990F4, .vi_mode = 0x800985C0, .vi_extend = 0x800991AC,
      .pi_table = 0x80098EBC, .cart = {0x80099100, 0x800A0210}};

static const Profile kProfiles[] = {
    {"ntsc-1.0-us", "USA", "1.0", false, "5bd1fe107bf8106b2ab6650abecd54d6", "ad69c91157f6705e8ab06c79fe08aad47bb57ba7"},
    {"ntsc-1.1-us", "USA", "1.1", false, "721fdcc6f5f34be55c43a807f2a16af4", "d3ecb253776cd847a5aa63d859d8c89a2f37b364"},
    {"ntsc-1.2-us", "USA", "1.2", false, "57a9719ad547c516342e1a15d5c28c3d", "41b3bdc48d98c48529219919015a1af22f5057c2",
     "12fcafeba93992facaf65c2ba00f3089", 0x7960,
     {"boot", 1, 0x80000460, 0x800065C0}, {"code", 27, 0x800116E0, 0x800E3600},
     {{0x800009EC, "dma_rom_to_ram"}, {0x80072774, "life_changes", HookKind::Before}, {0x8002347C, "link_struck", HookKind::Before}, {0x800140C4, "random_drop", HookKind::Filter}, {0x80000F80, "dma_request_sync", HookKind::Isolated},
      {0x800CD130, "overlay_relocated", HookKind::Before}, {0x80003230, "os_initialize"}, {0x80002C0C, "enqueue_and_yield"},
      {0x80002D64, "dispatch_thread"}, {0x800030E0, "thread_created", HookKind::Before}, {0x80003E80, "set_interrupt_mask"},
      {0x80005340, "disable_interrupts"}, {0x800053B0, "restore_interrupts"}, {0x80004F60, "get_count"},
      {0x80004FC0, "set_compare"}, {0x80004050, "get_memory_size"}, {0x800053D0, "vi_init"}, {0x80005510, "vi_swap_context"},
      {0x800059F0, "cart_rom_init"}, {0x800017B0, "drive_rom_init"}, {0x80004740, "pi_raw_read"}, {0x80005C80, "pi_raw_write"},
      {0x800048F0, "pi_raw_dma"}, {0x800CFBB0, "get_interrupt_mask"}, {0x8009C798, "scene_drawing_begins", HookKind::Before},
      {0x800A3C54, "task_submitted"}, {0x800CFFFC, "task_load"}, {0x800D018C, "task_start"}, {0x800D0F50, "task_yield"},
      {0x800D2E80, "task_yielded"}, {0x800D0EA0, "si_raw_dma"}, {0x800D30F0, "ai_set_frequency"}, {0x800D3970, "ai_get_length"},
      {0x800BC500, "ai_set_buffer"}, {0x800D32E0, "rcp_idle_status"}, {0x800D6110, "rcp_idle_status"},
      {0x800D32F0, "rcp_set_status"}, {0x80001640, "rcp_idle_status"}, {0x801CE9A0, "drive_present"}}, 0x800013E4, 0x800CD3F8, kNtscUS12System, {"n64dd", 28, 0x801C7740, 0x801D36D0}, &kOcarina, {{0x808A1CC0, 2}, {0x809887DC, 1}}},
    {"ntsc-1.0-jp", "JAPAN", "1.0", false, "9f04c8e68534b870f707c247fa4b50fc", "c892bbda3993e66bd0d56a10ecd30b1ee612210f",
     "963d8ee3bd921f4d3c833b82004a76d2", 0x7430,
     {"boot", 1, 0x80000460, 0x800060B0}, {"code", 27, 0x800110A0, 0x800E2FC0},
     {{0x8000085C, "dma_rom_to_ram"}, {0x800720BC, "life_changes", HookKind::Before}, {0x80022E3C, "link_struck", HookKind::Before}, {0x80013A84, "random_drop", HookKind::Filter}, {0x80000DF0, "dma_request_sync", HookKind::Isolated},
      {0x800CC8F0, "overlay_relocated", HookKind::Before}, {0x80003070, "os_initialize"}, {0x80002A4C, "enqueue_and_yield"},
      {0x80002BA4, "dispatch_thread"}, {0x80002F20, "thread_created", HookKind::Before}, {0x80003CC0, "set_interrupt_mask"},
      {0x80005130, "disable_interrupts"}, {0x800051A0, "restore_interrupts"}, {0x80004D50, "get_count"},
      {0x80004DB0, "set_compare"}, {0x80003E90, "get_memory_size"}, {0x800051C0, "vi_init"}, {0x80005300, "vi_swap_context"},
      {0x80005680, "cart_rom_init"}, {0x80001600, "drive_rom_init"}, {0x80004580, "pi_raw_read"}, {0x80005910, "pi_raw_write"},
      {0x800046E0, "pi_raw_dma"}, {0x800CF370, "get_interrupt_mask"}, {0x8009C0A8, "scene_drawing_begins", HookKind::Before},
      {0x800A3644, "task_submitted"}, {0x800CF7BC, "task_load"}, {0x800CF94C, "task_start"}, {0x800D0710, "task_yield"},
      {0x800D2690, "task_yielded"}, {0x800D0660, "si_raw_dma"}, {0x800D2900, "ai_set_frequency"}, {0x800D32E0, "ai_get_length"},
      {0x800BBE80, "ai_set_buffer"}, {0x800D2AF0, "rcp_idle_status"}, {0x800D5A80, "rcp_idle_status"},
      {0x800D2B00, "rcp_set_status"}, {0x80001490, "rcp_idle_status"}, {0x801CE120, "drive_present"}}, 0x80001254, 0x800CCBB8, kNtscJP10System, {"n64dd", 28, 0x801C6E80, 0x801D2E50}, &kOcarina, {{0x808A1B60, 2}, {0x8098844C, 1}}},
    {"ntsc-1.1-jp", "JAPAN", "1.1", false, "1bf5f42b98c3e97948f01155f12e2d88", "dbfc81f655187dc6fefd93fa6798face770d579d"},
    {"ntsc-1.2-jp", "JAPAN", "1.2", false, "2258052847bdd056c8406a9ef6427f13", "fa5f5942b27480d60243c2d52c0e93e26b9e6b86"},
    {"pal-1.0", "EUROPE", "1.0", false, "e040de91a74b61e3201db0e2323f768a", "328a1f1beba30ce5e178f031662019eb32c5f3b5",
     "f7e8dec14a2fbae90aafa838c801310f", 0x7950,
     {"boot", 1, 0x80000460, 0x80006560}, {"code", 28, 0x800116E0, 0x800E0F10},
     {{0x8000099C, "dma_rom_to_ram"}, {0x800726E4, "life_changes", HookKind::Before}, {0x80023468, "link_struck", HookKind::Before}, {0x800140C4, "random_drop", HookKind::Filter}, {0x80000F30, "dma_request_sync", HookKind::Isolated}, {0x800CD160, "overlay_relocated", HookKind::Before},
      {0x800031E0, "os_initialize"}, {0x80002BBC, "enqueue_and_yield"}, {0x80002D14, "dispatch_thread"},
      {0x80003090, "thread_created", HookKind::Before}, {0x80003E20, "set_interrupt_mask"}, {0x800052E0, "disable_interrupts"},
      {0x80005350, "restore_interrupts"}, {0x80004F00, "get_count"}, {0x80004F60, "set_compare"}, {0x80003FF0, "get_memory_size"},
      {0x80005370, "vi_init"}, {0x800054B0, "vi_swap_context"}, {0x80005990, "cart_rom_init"}, {0x80001760, "drive_rom_init"},
      {0x800046E0, "pi_raw_read"}, {0x80005C20, "pi_raw_write"}, {0x80004890, "pi_raw_dma"}, {0x800CFBE0, "get_interrupt_mask"},
      {0x8009C7F8, "scene_drawing_begins", HookKind::Before}, {0x800A3CB4, "task_submitted"}, {0x800D002C, "task_load"}, {0x800D01BC, "task_start"}, {0x800D0F80, "task_yield"}, {0x800D2EB0, "task_yielded"},
      {0x800D0ED0, "si_raw_dma"}, {0x800D3120, "ai_set_frequency"}, {0x800D39A0, "ai_get_length"}, {0x800BC500, "ai_set_buffer"},
      {0x800D3310, "rcp_idle_status"}, {0x800D6140, "rcp_idle_status"}, {0x800D3320, "rcp_set_status"}, {0x800015F0, "rcp_idle_status"}}, 0x80001394, 0x800CD428, kPalSystem, kN64dd10, &kOcarina, {{0x808A2740, 2}, {0x8098924C, 1}}},
    {"pal-1.1", "EUROPE", "1.1 (Rev A)", false, "d714580dd74c2c033f5e1b6dc0aeac77", "cfbb98d392e4a9d39da8285d10cbef3974c2f012",
     "fee6fe6e4cc6228aae02e15c40168aa1", 0x7950,
     {"boot", 1, 0x80000460, 0x80006560}, {"code", 28, 0x800116E0, 0x800E0F50},
     {{0x8000099C, "dma_rom_to_ram"}, {0x800726E4, "life_changes", HookKind::Before}, {0x80023468, "link_struck", HookKind::Before}, {0x800140C4, "random_drop", HookKind::Filter}, {0x80000F30, "dma_request_sync", HookKind::Isolated}, {0x800CD1A0, "overlay_relocated", HookKind::Before},
      {0x800031E0, "os_initialize"}, {0x80002BBC, "enqueue_and_yield"}, {0x80002D14, "dispatch_thread"},
      {0x80003090, "thread_created", HookKind::Before}, {0x80003E20, "set_interrupt_mask"}, {0x800052E0, "disable_interrupts"},
      {0x80005350, "restore_interrupts"}, {0x80004F00, "get_count"}, {0x80004F60, "set_compare"}, {0x80003FF0, "get_memory_size"},
      {0x80005370, "vi_init"}, {0x800054B0, "vi_swap_context"}, {0x80005990, "cart_rom_init"}, {0x80001760, "drive_rom_init"},
      {0x800046E0, "pi_raw_read"}, {0x80005C20, "pi_raw_write"}, {0x80004890, "pi_raw_dma"}, {0x800CFC20, "get_interrupt_mask"},
      {0x8009C7F8, "scene_drawing_begins", HookKind::Before}, {0x800A3CF4, "task_submitted"}, {0x800D006C, "task_load"}, {0x800D01FC, "task_start"}, {0x800D0FC0, "task_yield"}, {0x800D2EF0, "task_yielded"},
      {0x800D0F10, "si_raw_dma"}, {0x800D3160, "ai_set_frequency"}, {0x800D39E0, "ai_get_length"}, {0x800BC540, "ai_set_buffer"},
      {0x800D3350, "rcp_idle_status"}, {0x800D6180, "rcp_idle_status"}, {0x800D3360, "rcp_set_status"}, {0x800015F0, "rcp_idle_status"}}, 0x80001394, 0x800CD468, kPalSystem, kN64dd11, &kOcarina, {{0x808A2850, 2}, {0x8098937C, 1}}},
    {"gc-eu", "EUROPE", "GameCube", true, "2c27b4e000e85fd78dbca551f1b1c965", "0227d7c0074f2d0ac935631990da8ec5914597b4",
     "05d6c0a3528d6de7472e5a98520d9f46", 0x7170,
     {"boot", 1, 0x80000460, 0x80005FC0}, {"code", 28, 0x80010F00, 0x800E11C0},
     {{0x80000980, "dma_rom_to_ram"}, {0x80071BCC, "life_changes", HookKind::Before}, {0x80022C64, "link_struck", HookKind::Before}, {0x800138EC, "random_drop", HookKind::Filter}, {0x80000E5C, "dma_request_sync", HookKind::Isolated}, {0x800CD2C0, "overlay_relocated", HookKind::Before},
      {0x80001E1C, "os_initialize"}, {0x800029D4, "enqueue_and_yield"}, {0x80002B34, "dispatch_thread"},
      {0x80002F10, "thread_created", HookKind::Before}, {0x80003900, "set_interrupt_mask"}, {0x80004EC0, "disable_interrupts"},
      {0x80004F30, "restore_interrupts"}, {0x80004AE0, "get_count"}, {0x80004B40, "set_compare"}, {0x80003AC0, "get_memory_size"},
      {0x80004F50, "vi_init"}, {0x80005070, "vi_swap_context"}, {0x80005550, "cart_rom_init"}, {0x80001420, "drive_rom_init"},
      {0x80004170, "pi_raw_read"}, {0x80005790, "pi_raw_write"}, {0x80004320, "pi_raw_dma"}, {0x8009BE30, "scene_drawing_begins", HookKind::Before}, {0x800A2FF4, "task_submitted"}, {0x800D05AC, "task_load"},
      {0x800D0714, "task_start"}, {0x800D1480, "task_yield"}, {0x800D3260, "task_yielded"}, {0x800D13D0, "si_raw_dma"},
      {0x800D3490, "ai_set_frequency"}, {0x800D3CA0, "ai_get_length"}, {0x800BC7E0, "ai_set_buffer"}, {0x800D3660, "rcp_idle_status"},
      {0x800D64F0, "rcp_idle_status"}, {0x800D3670, "rcp_set_status"}}, 0x800012B4, 0x800CD500, kGameCubeSystem, {}, &kOcarina, {{0x808BB6E0, 2}, {0x8094584C, 1}}},
    {"mm-pal-1.0", "EUROPE", "1.0", false, "", "c04599cdafee1c84a7af9a71df68f139179ada84",
     "c3f60c91a1928245a9eeb91c12171000", 0x1A650,
     {"boot", 1, 0x80080060, 0x80096A20}, {"code", 49, 0x800A5D60, 0x801AB5D0},
     {{0x800807E0, "dma_rom_to_ram"}, {0x801158AC, "life_changes", HookKind::Before}, {0x800B8814, "link_struck", HookKind::Before}, {0x800A7FC8, "random_drop", HookKind::Filter}, {0x80080CE0, "dma_request_sync", HookKind::Isolated}, {0x80084A00, "overlay_relocated", HookKind::Before},
      {0x80084E10, "overlay_relocated", HookKind::Before}, {0x80168EC0, "scene_drawing_begins", HookKind::Before}, {0x80177EAC, "task_submitted"},
      {0x8008A76C, "os_initialize"}, {0x8008EE40, "unmap_memory"}, {0x800891A4, "enqueue_and_yield"}, {0x80089304, "dispatch_thread"},
      {0x80089EA0, "thread_created", HookKind::Before}, {0x80088070, "set_interrupt_mask"}, {0x80091AC0, "disable_interrupts"},
      {0x80091B30, "restore_interrupts"}, {0x8008D320, "get_count"}, {0x800912E0, "set_compare"}, {0x8008D3B0, "get_memory_size"},
      {0x80091B50, "vi_init"}, {0x80091C70, "vi_swap_context"}, {0x80092980, "cart_rom_init"},
      {0x8008FD60, "pi_raw_read"}, {0x80094050, "pi_raw_write"}, {0x80090120, "pi_raw_dma"}, {0x80088110, "get_interrupt_mask"},
      {0x800886EC, "task_load"}, {0x80088854, "task_start"}, {0x8008AFC0, "task_yield"}, {0x80090300, "task_yielded"}, {0x8008ADE0, "si_raw_dma"},
      {0x80090B50, "ai_set_frequency"}, {0x80093C00, "ai_get_length"}, {0x80195280, "ai_set_buffer"}, {0x80091300, "rcp_idle_status"},
      {0x800952D0, "rcp_idle_status"}, {0x80091310, "rcp_set_status"}}, 0x800811C8, 0x8008507C, kMajora10System, {}, &kMajora},
    {"mm-pal-1.1", "EUROPE", "1.1 (Rev A)", false, "", "bb4e4757d10727c7584c59c1f2e5f44196e9c293",
     "728d503bddc7c3d27f561c398f2bf863", 0x1A8D0,
     {"boot", 1, 0x80080060, 0x80096B60}, {"code", 49, 0x800A5FE0, 0x801AB970},
     {{0x800807E0, "dma_rom_to_ram"}, {0x80115B2C, "life_changes", HookKind::Before}, {0x800B8A94, "link_struck", HookKind::Before}, {0x800A8248, "random_drop", HookKind::Filter}, {0x80080CE0, "dma_request_sync", HookKind::Isolated},
      {0x80084A00, "overlay_relocated", HookKind::Before}, {0x80084E40, "overlay_relocated", HookKind::Before},
      {0x80169200, "scene_drawing_begins", HookKind::Before}, {0x801781EC, "task_submitted"}, {0x8008A89C, "os_initialize"},
      {0x8008EF80, "unmap_memory"}, {0x800892E4, "enqueue_and_yield"}, {0x80089444, "dispatch_thread"},
      {0x80089FE0, "thread_created", HookKind::Before}, {0x800881B0, "set_interrupt_mask"}, {0x80091C00, "disable_interrupts"},
      {0x80091C70, "restore_interrupts"}, {0x8008D460, "get_count"}, {0x80091420, "set_compare"}, {0x8008D4F0, "get_memory_size"},
      {0x80091C90, "vi_init"}, {0x80091DB0, "vi_swap_context"}, {0x80092AC0, "cart_rom_init"}, {0x8008FEA0, "pi_raw_read"},
      {0x80094190, "pi_raw_write"}, {0x80090260, "pi_raw_dma"}, {0x80088250, "get_interrupt_mask"}, {0x8008882C, "task_load"},
      {0x80088994, "task_start"}, {0x8008B0F0, "task_yield"}, {0x80090440, "task_yielded"}, {0x8008AF10, "si_raw_dma"},
      {0x80090C90, "ai_set_frequency"}, {0x80093D40, "ai_get_length"}, {0x80195620, "ai_set_buffer"},
      {0x80091440, "rcp_idle_status"}, {0x80095410, "rcp_idle_status"}, {0x80091450, "rcp_set_status"}}, 0x800811C8, 0x80085074, kMajora11System, {}, &kMajora},
    {"mm-gc-eu", "EUROPE", "GameCube", true, "", "a849a65e56d57d4dd98b550524150f898df90a9f",
     "25676d7989c7b45b876d78c26b1be8e0", 0x1AE90,
     {"boot", 1, 0x80080060, 0x80097020}, {"code", 49, 0x800A65A0, 0x801A9F30},
     {{0x800807F0, "dma_rom_to_ram"}, {0x801160FC, "life_changes", HookKind::Before}, {0x800B9054, "link_struck", HookKind::Before}, {0x800A8808, "random_drop", HookKind::Filter}, {0x80080CF0, "dma_request_sync", HookKind::Isolated},
      {0x80084B60, "overlay_relocated", HookKind::Before}, {0x80169A00, "scene_drawing_begins", HookKind::Before},
      {0x80176BAC, "task_submitted"}, {0x8008AD5C, "os_initialize"}, {0x8008F440, "unmap_memory"}, {0x800897A4, "enqueue_and_yield"},
      {0x80089904, "dispatch_thread"}, {0x8008A4A0, "thread_created", HookKind::Before}, {0x80088660, "set_interrupt_mask"},
      {0x800920C0, "disable_interrupts"}, {0x80092130, "restore_interrupts"}, {0x8008D920, "get_count"}, {0x800918E0, "set_compare"},
      {0x8008D9B0, "get_memory_size"}, {0x80092150, "vi_init"}, {0x80092270, "vi_swap_context"}, {0x80092F80, "cart_rom_init"},
      {0x80090360, "pi_raw_read"}, {0x80094650, "pi_raw_write"}, {0x80090720, "pi_raw_dma"}, {0x80088700, "get_interrupt_mask"},
      {0x80088CEC, "task_load"}, {0x80088E54, "task_start"}, {0x8008B5B0, "task_yield"}, {0x80090900, "task_yielded"},
      {0x8008B3D0, "si_raw_dma"}, {0x80091150, "ai_set_frequency"}, {0x80094200, "ai_get_length"}, {0x80193BE0, "ai_set_buffer"},
      {0x80091900, "rcp_idle_status"}, {0x800958D0, "rcp_idle_status"}, {0x80091910, "rcp_set_status"}}, 0x800811D8, 0x80086120, kMajoraGcSystem, {}, &kMajora},
    {"mm-ntsc-1.0-us", "USA", "1.0", false, "", "d6133ace5afaa0882cf214cf88daba39e266c078",
     "52ef3da1fb7520dae12e985b68c2de7f", 0x1A500,
     {"boot", 1, 0x80080060, 0x800969C0}, {"code", 31, 0x800A5AC0, 0x801AAAB0},
     {{0x80080790, "dma_rom_to_ram"}, {0x80115908, "life_changes", HookKind::Before}, {0x800B8D10, "link_struck", HookKind::Before}, {0x800A7D28, "random_drop", HookKind::Filter}, {0x80080C90, "dma_request_sync", HookKind::Isolated},
      {0x800849A0, "overlay_relocated", HookKind::Before}, {0x80084DB0, "overlay_relocated", HookKind::Before},
      {0x80168090, "scene_drawing_begins", HookKind::Before}, {0x80177018, "task_submitted"}, {0x8008A6FC, "os_initialize"},
      {0x8008EDE0, "unmap_memory"}, {0x80089144, "enqueue_and_yield"}, {0x800892A4, "dispatch_thread"},
      {0x80089E40, "thread_created", HookKind::Before}, {0x80088010, "set_interrupt_mask"}, {0x80091A60, "disable_interrupts"},
      {0x80091AD0, "restore_interrupts"}, {0x8008D2C0, "get_count"}, {0x80091280, "set_compare"}, {0x8008D350, "get_memory_size"},
      {0x80091AF0, "vi_init"}, {0x80091C10, "vi_swap_context"}, {0x80092920, "cart_rom_init"}, {0x8008FD00, "pi_raw_read"},
      {0x80093FF0, "pi_raw_write"}, {0x800900C0, "pi_raw_dma"}, {0x800880B0, "get_interrupt_mask"}, {0x8008868C, "task_load"},
      {0x800887F4, "task_start"}, {0x8008AF50, "task_yield"}, {0x800902A0, "task_yielded"}, {0x8008AD70, "si_raw_dma"},
      {0x80090AF0, "ai_set_frequency"}, {0x80093BA0, "ai_get_length"}, {0x80194790, "ai_set_buffer"},
      {0x800912A0, "rcp_idle_status"}, {0x80095270, "rcp_idle_status"}, {0x800912B0, "rcp_set_status"}}, 0x80081178, 0x8008501C, kMajoraUsSystem, {}, &kMajora},
    {"mm-ntsc-1.0-jp", "JAPAN", "1.0", false, "", "5fb2301aacbf85278af30dca3e4194ad48599e36",
     "654632b1b4d95a5a52778ca4aaa666bd", 0x1C110,
     {"boot", 1, 0x80080060, 0x80097980}, {"code", 28, 0x800A76A0, 0x801A5990},
     {{0x80080790, "dma_rom_to_ram"}, {0x80117448, "life_changes", HookKind::Before}, {0x800BA8F0, "link_struck", HookKind::Before}, {0x800A9908, "random_drop", HookKind::Filter}, {0x80080C84, "dma_request_sync", HookKind::Isolated},
      {0x80084E90, "overlay_relocated", HookKind::Before}, {0x80085540, "overlay_relocated", HookKind::Before},
      {0x80164310, "scene_drawing_begins", HookKind::Before}, {0x801723E4, "task_submitted"}, {0x8008B69C, "os_initialize"},
      {0x8008FD80, "unmap_memory"}, {0x8008A0E4, "enqueue_and_yield"}, {0x8008A244, "dispatch_thread"},
      {0x8008ADE0, "thread_created", HookKind::Before}, {0x80088FB0, "set_interrupt_mask"}, {0x80092A00, "disable_interrupts"},
      {0x80092A70, "restore_interrupts"}, {0x8008E260, "get_count"}, {0x80092220, "set_compare"}, {0x8008E2F0, "get_memory_size"},
      {0x80092A90, "vi_init"}, {0x80092BB0, "vi_swap_context"}, {0x800938C0, "cart_rom_init"}, {0x80090CA0, "pi_raw_read"},
      {0x80094FB0, "pi_raw_write"}, {0x80091060, "pi_raw_dma"}, {0x80089050, "get_interrupt_mask"}, {0x8008962C, "task_load"},
      {0x80089794, "task_start"}, {0x8008BEF0, "task_yield"}, {0x80091240, "task_yielded"}, {0x8008BD10, "si_raw_dma"},
      {0x80091A90, "ai_set_frequency"}, {0x80094B60, "ai_get_length"}, {0x8018F840, "ai_set_buffer"},
      {0x80092240, "rcp_idle_status"}, {0x80096230, "rcp_idle_status"}, {0x80092250, "rcp_set_status"}, {0x80081970, "rcp_idle_status"}}, 0x80081160, 0x80085808, kMajoraJpSystem, {}, &kMajora},
};

std::span<const Profile> profiles() { return kProfiles; }
const Profile* find_profile_by_id(const std::string& id) {
    for (auto& p : kProfiles) if (id == p.id) return &p;
    return nullptr;
}

// Majora's Mask. Empreintes relevées sur les fichiers de l'utilisateur, faute de liste publiée trouvée. Les dates de compilation
// inscrites dans la 1.1 et la version de mise au point sont celles que donne The Cutting Room Floor ; 1.0 et GameCube : non recoupées.
static const struct { const char *sha1, *region, *revision; } kMajoraRoms[] = {
    {"b38b71d2961dffb523020a67f4807a4b704e347a", "EUROPE", "1.1, mise au point"}};

// Ocarina of Time : autres éditions connues, empreintes publiées par Shipwright (docs/supportedHashes.json).
static const struct { const char *sha1, *region, *revision; } kOcarinaRoms[] = {
    {"b82710ba2bd3b4c6ee8aa1a7e9acf787dfc72e9b", "USA", "GameCube"},
    {"8b5d13aac69bfbf989861cfdc50b1d840945fc1d", "USA", "GameCube, Master Quest"},
    {"0769c84615422d60f16925cd859593cdfa597f84", "JAPAN", "GameCube"},
    {"2ce2d1a9f0534c9cd9fa04ea5317b80da21e5e73", "JAPAN", "GameCube, Collector's Edition"},
    {"dd14e143c4275861fe93ea79d0c02e36ae8c6c2f", "JAPAN", "GameCube, Master Quest"},
    {"f46239439f59a2a594ef83cf68ef65043b1bffe2", "EUROPE", "GameCube, Master Quest"}};

std::optional<Identity> identify(const std::string& sha1) {
    for (auto& p : kProfiles) if (sha1 == p.sha1) return Identity{p.game->name, p.region, p.revision, &p};
    for (auto& o : kOcarinaRoms) if (sha1 == o.sha1) return Identity{"Ocarina of Time", o.region, o.revision};
    for (auto& m : kMajoraRoms) if (sha1 == m.sha1) return Identity{"Majora's Mask", m.region, m.revision};
    return {};
}

} // namespace ozld::n64
