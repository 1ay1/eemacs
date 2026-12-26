// eemacs::core — the theme catalogue (themes.hpp). Each scheme's colours are
// its authors' published palette; what each paints is in ThemeSpec.

#include <eemacs/core/themes.hpp>

#include "scheme_themes.hpp"

#include <array>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <unistd.h>
#include <unordered_map>
#include <utility>
#include <vector>

namespace eemacs::core {

namespace {

constexpr bool D = true, L = false;

constexpr ThemeSpec kSpecs[] = {
    // ── dark ────────────────────────────────────────────────────────────────
    // Catppuccin Mocha, accent Mauve — the eemacs house look.
    {"eemacs-mocha", "Mocha", D,
     {0x11111B, 0x181825, 0x1E1E2E, 0x313244, 0x45475A, 0x585B70, 0x262637}, {0xCDD6F4, 0xA6ADC8, 0x7F849C},
     {0xCBA6F7, 0x89B4FA, 0x89DCEB, 0x94E2D5, 0xA6E3A1, 0xF9E2AF, 0xFAB387, 0xF38BA8, 0xF5C2E7, 0xB4BEFE}},
    {"catppuccin-macchiato", "Catppuccin Macchiato", D,
     {0x181926, 0x1E2030, 0x24273A, 0x363A4F, 0x494D64, 0x5B6078, 0x2A2E42}, {0xCAD3F5, 0xA5ADCB, 0x8087A2},
     {0xC6A0F6, 0x8AADF4, 0x91D7E3, 0x8BD5CA, 0xA6DA95, 0xEED49F, 0xF5A97F, 0xED8796, 0xF5BDE6, 0xB7BDF8}},
    {"catppuccin-frappe", "Catppuccin Frapp\u00e9", D,
     {0x232634, 0x292C3C, 0x303446, 0x414559, 0x51576D, 0x626880, 0x373B4F}, {0xC6D0F5, 0xA5ADCE, 0x838BA7},
     {0xCA9EE6, 0x8CAAEE, 0x99D1DB, 0x81C8BE, 0xA6D189, 0xE5C890, 0xEF9F76, 0xE78284, 0xF4B8E4, 0xBABBF1}},
    {"one-dark", "One Dark", D,
     {0x1B1D23, 0x21252B, 0x282C34, 0x3A3F4B, 0x4B5263, 0x5C6370, 0x2F343E}, {0xABB2BF, 0x9DA5B4, 0x5C6370},
     {0x61AFEF, 0x61AFEF, 0x56B6C2, 0x56B6C2, 0x98C379, 0xE5C07B, 0xD19A66, 0xE06C75, 0xC678DD, 0xE06C75},
     {.keyword = 0xC678DD}},
    {"tokyo-night", "Tokyo Night", D,
     {0x13141C, 0x16161E, 0x1A1B26, 0x292E42, 0x3B4261, 0x545C7E, 0x1F2335}, {0xC0CAF5, 0xA9B1D6, 0x737AA2},
     {0x7AA2F7, 0x7AA2F7, 0x7DCFFF, 0x73DACA, 0x9ECE6A, 0xE0AF68, 0xFF9E64, 0xF7768E, 0xBB9AF7, 0xB4F9F8},
     {.keyword = 0xBB9AF7}},
    {"tokyo-night-storm", "Tokyo Night Storm", D,
     {0x1B1E2D, 0x1F2335, 0x24283B, 0x292E42, 0x3B4261, 0x545C7E, 0x2A2F45}, {0xC0CAF5, 0xA9B1D6, 0x737AA2},
     {0x7AA2F7, 0x7AA2F7, 0x7DCFFF, 0x73DACA, 0x9ECE6A, 0xE0AF68, 0xFF9E64, 0xF7768E, 0xBB9AF7, 0xB4F9F8},
     {.keyword = 0xBB9AF7}},
    {"tokyo-night-moon", "Tokyo Night Moon", D,
     {0x191B28, 0x1E2030, 0x222436, 0x2F334D, 0x3B4261, 0x636DA6, 0x2A2D44}, {0xC8D3F5, 0xB4C2F0, 0x7A88CF},
     {0x82AAFF, 0x82AAFF, 0x86E1FC, 0x4FD6BE, 0xC3E88D, 0xFFC777, 0xFF966C, 0xFF757F, 0xFCA7EA, 0x65BCFF},
     {.keyword = 0xC099FF}},
    {"dracula", "Dracula", D,
     {0x191A21, 0x21222C, 0x282A36, 0x44475A, 0x565971, 0x6272A4, 0x343746}, {0xF8F8F2, 0xD8D8D2, 0x6272A4},
     {0xBD93F9, 0x50FA7B, 0x8BE9FD, 0x8BE9FD, 0x50FA7B, 0xF1FA8C, 0xBD93F9, 0xFF5555, 0xFF79C6, 0xFFB86C},
     {.keyword = 0xFF79C6, .string = 0xF1FA8C, .type = 0x8BE9FD, .op = 0xFF79C6}},
    {"nord", "Nord", D,
     {0x242933, 0x2B303B, 0x2E3440, 0x3B4252, 0x434C5E, 0x4C566A, 0x353B49}, {0xECEFF4, 0xD8DEE9, 0x8A93A6},
     {0x88C0D0, 0x81A1C1, 0x88C0D0, 0x8FBCBB, 0xA3BE8C, 0xEBCB8B, 0xD08770, 0xBF616A, 0xB48EAD, 0x5E81AC}},
    {"gruvbox-dark", "Gruvbox Dark", D,
     {0x1D2021, 0x1D2021, 0x282828, 0x3C3836, 0x504945, 0x665C54, 0x32302F}, {0xEBDBB2, 0xD5C4A1, 0x928374},
     {0xFE8019, 0x83A598, 0x8EC07C, 0x8EC07C, 0xB8BB26, 0xFABD2F, 0xD3869B, 0xFB4934, 0xD3869B, 0x83A598}},
    {"gruvbox-dark-hard", "Gruvbox Dark Hard", D,
     {0x141617, 0x191B1C, 0x1D2021, 0x3C3836, 0x504945, 0x665C54, 0x282828}, {0xEBDBB2, 0xD5C4A1, 0x928374},
     {0xFE8019, 0x83A598, 0x8EC07C, 0x8EC07C, 0xB8BB26, 0xFABD2F, 0xD3869B, 0xFB4934, 0xD3869B, 0x83A598}},
    {"rose-pine", "Ros\u00e9 Pine", D,
     {0x12101A, 0x16141F, 0x191724, 0x26233A, 0x403D52, 0x524F67, 0x1F1D2E}, {0xE0DEF4, 0x908CAA, 0x6E6A86},
     {0xC4A7E7, 0xEBBCBA, 0x9CCFD8, 0x9CCFD8, 0x9CCFD8, 0xF6C177, 0xEBBCBA, 0xEB6F92, 0xC4A7E7, 0xC4A7E7},
     {.keyword = 0x31748F, .string = 0xF6C177, .type = 0x9CCFD8}},
    {"rose-pine-moon", "Ros\u00e9 Pine Moon", D,
     {0x1B1A2B, 0x1F1D30, 0x232136, 0x393552, 0x44415A, 0x56526E, 0x2A273F}, {0xE0DEF4, 0x908CAA, 0x6E6A86},
     {0xC4A7E7, 0xEA9A97, 0x9CCFD8, 0x9CCFD8, 0x9CCFD8, 0xF6C177, 0xEA9A97, 0xEB6F92, 0xC4A7E7, 0xC4A7E7},
     {.keyword = 0x3E8FB0, .string = 0xF6C177, .type = 0x9CCFD8}},
    {"kanagawa-wave", "Kanagawa Wave", D,
     {0x16161D, 0x1A1A22, 0x1F1F28, 0x2A2A37, 0x363646, 0x54546D, 0x252530}, {0xDCD7BA, 0xC8C093, 0x727169},
     {0x7E9CD8, 0x7E9CD8, 0x7FB4CA, 0x7AA89F, 0x98BB6C, 0xE6C384, 0xFFA066, 0xE46876, 0xD27E99, 0xE6C384},
     {.keyword = 0x957FB8, .type = 0x7AA89F, .number = 0xD27E99, .op = 0xC0A36E}},
    {"kanagawa-dragon", "Kanagawa Dragon", D,
     {0x0D0C0C, 0x12120F, 0x181616, 0x282727, 0x393836, 0x625E5A, 0x1D1C19}, {0xC5C9C5, 0xA6A69C, 0x7A8382},
     {0x8BA4B0, 0x8BA4B0, 0x949FB5, 0x8EA4A2, 0x8A9A7B, 0xC4B28A, 0xB6927B, 0xC4746E, 0xA292A3, 0xC4B28A},
     {.keyword = 0x8992A7, .type = 0x8EA4A2, .number = 0xA292A3, .op = 0xC4746E}},
    {"everforest-dark", "Everforest Dark", D,
     {0x1E2326, 0x232A2E, 0x2D353B, 0x3D484D, 0x475258, 0x56635F, 0x343F44}, {0xD3C6AA, 0x9DA9A0, 0x859289},
     {0xA7C080, 0xA7C080, 0x7FBBB3, 0x83C092, 0xA7C080, 0xDBBC7F, 0xD699B6, 0xE67E80, 0xD699B6, 0x7FBBB3},
     {.keyword = 0xE67E80, .string = 0x83C092, .op = 0xE69875}},
    {"github-dark", "GitHub Dark", D,
     {0x010409, 0x010409, 0x0D1117, 0x21262D, 0x30363D, 0x484F58, 0x161B22}, {0xE6EDF3, 0xB1BAC4, 0x8B949E},
     {0x58A6FF, 0xD2A8FF, 0x79C0FF, 0x39C5CF, 0x3FB950, 0xD29922, 0x79C0FF, 0xF85149, 0xFF7B72, 0x79C0FF},
     {.keyword = 0xFF7B72, .string = 0xA5D6FF, .type = 0xFFA657}},
    {"github-dark-dimmed", "GitHub Dark Dimmed", D,
     {0x171B21, 0x1C2128, 0x22272E, 0x373E47, 0x444C56, 0x545D68, 0x2D333B}, {0xADBAC7, 0x909DAB, 0x768390},
     {0x539BF5, 0xDCBDFB, 0x6CB6FF, 0x39C5CF, 0x57AB5A, 0xC69026, 0x6CB6FF, 0xE5534B, 0xF47067, 0x6CB6FF},
     {.keyword = 0xF47067, .string = 0x96D0FF, .type = 0xF69D50}},
    {"ayu-dark", "Ayu Dark", D,
     {0x07090D, 0x0B0E14, 0x0D1017, 0x1B1F29, 0x2D3640, 0x475266, 0x141821}, {0xBFBDB6, 0x8A9199, 0x636A72},
     {0xE6B450, 0xFFB454, 0x39BAE6, 0x95E6CB, 0xAAD94C, 0xE6B450, 0xD2A6FF, 0xF07178, 0xE6B673, 0xF07178},
     {.keyword = 0xFF8F40, .type = 0x59C2FF, .op = 0xF29668}},
    {"ayu-mirage", "Ayu Mirage", D,
     {0x171B24, 0x1C212B, 0x1F2430, 0x2A3040, 0x3A4254, 0x5C6773, 0x262C3A}, {0xCCCAC2, 0x8A9199, 0x6C7A8B},
     {0xFFCC66, 0xFFD173, 0x5CCFE6, 0x95E6CB, 0xD5FF80, 0xFFCC66, 0xDFBFFF, 0xF28779, 0xFFDFB3, 0xF28779},
     {.keyword = 0xFFAD66, .type = 0x73D0FF, .op = 0xF29E74}},
    {"solarized-dark", "Solarized Dark", D,
     {0x00212B, 0x00242E, 0x002B36, 0x073642, 0x0F4A59, 0x586E75, 0x073642}, {0x93A1A1, 0x839496, 0x586E75},
     {0x268BD2, 0x268BD2, 0x2AA198, 0x2AA198, 0x859900, 0xB58900, 0xCB4B16, 0xDC322F, 0xD33682, 0x6C71C4},
     {.keyword = 0x859900, .string = 0x2AA198}},
    {"monokai", "Monokai", D,
     {0x1A1B17, 0x1E1F1C, 0x272822, 0x3E3D32, 0x49483E, 0x75715E, 0x2F3029}, {0xF8F8F2, 0xCFCFC2, 0x88846F},
     {0xF92672, 0xA6E22E, 0x66D9EF, 0x66D9EF, 0xA6E22E, 0xE6DB74, 0xAE81FF, 0xF92672, 0xF92672, 0xFD971F},
     {.string = 0xE6DB74, .type = 0x66D9EF, .op = 0xF92672}},
    {"monokai-pro", "Monokai Pro", D,
     {0x19181A, 0x221F22, 0x2D2A2E, 0x403E41, 0x5B595C, 0x727072, 0x363337}, {0xFCFCFA, 0xC1C0C0, 0x8B888F},
     {0xFFD866, 0xA9DC76, 0x78DCE8, 0x78DCE8, 0xA9DC76, 0xFFD866, 0xAB9DF2, 0xFF6188, 0xFF6188, 0xFC9867},
     {.keyword = 0xFF6188, .string = 0xFFD866, .type = 0x78DCE8, .op = 0xFF6188}},
    {"night-owl", "Night Owl", D,
     {0x010E1A, 0x01111D, 0x011627, 0x122D42, 0x1D3B53, 0x35506A, 0x0B2942}, {0xD6DEEB, 0xA7B6C9, 0x637777},
     {0x82AAFF, 0x82AAFF, 0x7FDBCA, 0x21C7A8, 0xADDB67, 0xFFCB8B, 0xF78C6C, 0xEF5350, 0xC792EA, 0x80CBC4},
     {.keyword = 0xC792EA, .string = 0xECC48D, .op = 0xC792EA}},
    {"palenight", "Palenight", D,
     {0x1B1E2B, 0x242837, 0x292D3E, 0x3A3F58, 0x4E5579, 0x676E95, 0x2F3447}, {0xBFC7D5, 0xA6ACCD, 0x676E95},
     {0xC792EA, 0x82AAFF, 0x89DDFF, 0x80CBC4, 0xC3E88D, 0xFFCB6B, 0xF78C6C, 0xFF5370, 0xC792EA, 0xF07178}},
    {"material-ocean", "Material Ocean", D,
     {0x07080C, 0x090B10, 0x0F111A, 0x1A1C25, 0x2A2D3E, 0x464B5D, 0x15171F}, {0xA6ACCD, 0x8F93A2, 0x5A6078},
     {0x84FFFF, 0x82AAFF, 0x89DDFF, 0x80CBC4, 0xC3E88D, 0xFFCB6B, 0xF78C6C, 0xFF5370, 0xC792EA, 0xF07178},
     {.keyword = 0xC792EA}},
    {"material-darker", "Material Darker", D,
     {0x141414, 0x1A1A1A, 0x212121, 0x2C2C2C, 0x424242, 0x616161, 0x292929}, {0xEEFFFF, 0xB0BEC5, 0x616161},
     {0xFF9800, 0x82AAFF, 0x89DDFF, 0x80CBC4, 0xC3E88D, 0xFFCB6B, 0xF78C6C, 0xFF5370, 0xC792EA, 0xF07178},
     {.keyword = 0xC792EA}},
    {"vscode-dark", "VS Code Dark", D,
     {0x141414, 0x181818, 0x1F1F1F, 0x2B2B2B, 0x3C3C3C, 0x5A5A5A, 0x252526}, {0xD4D4D4, 0x9D9D9D, 0x858585},
     {0x0078D4, 0xDCDCAA, 0x4FC1FF, 0x4EC9B0, 0x89D185, 0xCCA700, 0xB5CEA8, 0xF14C4C, 0xC586C0, 0x9CDCFE},
     {.keyword = 0x569CD6, .string = 0xCE9178, .type = 0x4EC9B0, .op = 0xD4D4D4, .builtin = 0xDCDCAA, .comment = 0x6A9955}},
    {"doom-one", "Doom One", D,
     {0x1B2229, 0x21242B, 0x282C34, 0x3F444A, 0x5B6268, 0x73797E, 0x2F343F}, {0xBBC2CF, 0x9CA0A4, 0x5B6268},
     {0x51AFEF, 0xC678DD, 0x46D9FF, 0x4DB5BD, 0x98BE65, 0xECBE7B, 0xDA8548, 0xFF6C6B, 0xA9A1E1, 0xDCAEEA},
     {.op = 0x51AFEF, .builtin = 0xC678DD}},
    {"oxocarbon", "Oxocarbon", D,
     {0x0B0B0B, 0x131313, 0x161616, 0x262626, 0x393939, 0x525252, 0x1E1E1E}, {0xF2F4F8, 0xB6BBC2, 0x6F6F6F},
     {0x78A9FF, 0xFF7EB6, 0x3DDBD9, 0x08BDBA, 0x42BE65, 0xFDDC69, 0x82CFFF, 0xEE5396, 0x3DDBD9, 0x33B1FF},
     {.string = 0xBE95FF, .type = 0x08BDBA}},
    {"nightfox", "Nightfox", D,
     {0x0E141C, 0x131A24, 0x192330, 0x29394F, 0x39506D, 0x4E6585, 0x212E3F}, {0xCDCECF, 0xAEAFB0, 0x738091},
     {0x719CD6, 0x719CD6, 0x63CDCF, 0x63CDCF, 0x81B29A, 0xDBC074, 0xF4A261, 0xC94F6D, 0xD67AD2, 0xB8C5D6},
     {.keyword = 0x9D79D6, .op = 0xAEAFB0}},
    {"iceberg", "Iceberg", D,
     {0x0A0C11, 0x0F1117, 0x161821, 0x1E2132, 0x2E3244, 0x444B71, 0x1C1F2B}, {0xC6C8D1, 0xA5A8B8, 0x6B7089},
     {0x84A0C6, 0x84A0C6, 0x89B8C2, 0x89B8C2, 0xB4BE82, 0xE2A478, 0xA093C7, 0xE27878, 0xB4BE82, 0x89B8C2},
     {.string = 0x89B8C2, .type = 0x84A0C6}},
    {"poimandres", "Poimandres", D,
     {0x13151B, 0x171922, 0x1B1E28, 0x303340, 0x3D4153, 0x506477, 0x232733}, {0xE4F0FB, 0xA6ACCD, 0x767C9D},
     {0xADD7FF, 0xADD7FF, 0x89DDFF, 0x5DE4C7, 0x5DE4C7, 0xFFFAC2, 0x5DE4C7, 0xD0679D, 0x91B4D5, 0x91B4D5},
     {.keyword = 0x91B4D5}},
    {"vesper", "Vesper", D,
     {0x080808, 0x0C0C0C, 0x101010, 0x232323, 0x343434, 0x505050, 0x161616}, {0xFFFFFF, 0xA0A0A0, 0x6E6E6E},
     {0xFFC799, 0xFFC799, 0x99FFE4, 0x99FFE4, 0x99FFE4, 0xFFC799, 0xFFC799, 0xFF8080, 0xA0A0A0, 0xD6D6D6},
     {.keyword = 0xA0A0A0, .op = 0xA0A0A0}},
    {"horizon", "Horizon", D,
     {0x16161C, 0x1A1C23, 0x1C1E26, 0x2E303E, 0x454861, 0x6C6F93, 0x232530}, {0xD5D8DA, 0xA4A7B5, 0x6C6F93},
     {0xE95678, 0x25B0BC, 0x26BBD9, 0x21BFC2, 0x29D398, 0xFAC29A, 0xF09483, 0xF43E5C, 0xB877DB, 0xE95678},
     {.keyword = 0xB877DB, .string = 0xFAB795, .op = 0xBBBBBB}},
    {"andromeda", "Andromeda", D,
     {0x17191E, 0x1C1E24, 0x23262E, 0x2F323C, 0x3D4352, 0x5F6167, 0x2B2F38}, {0xD5CED9, 0xA8A3AD, 0x7A7C85},
     {0x00E8C6, 0xFFE66D, 0x7CB7FF, 0x00E8C6, 0x96E072, 0xFFE66D, 0xF39C12, 0xFC644D, 0xF92672, 0x00E8C6},
     {.keyword = 0xC74DED, .op = 0xEE5D43}},
    {"aura", "Aura", D,
     {0x0C0B10, 0x110F18, 0x15141B, 0x29263C, 0x3D375E, 0x4D4674, 0x1F1D28}, {0xEDECEE, 0xADACAE, 0x6D6D6D},
     {0xA277FF, 0xFFCA85, 0x82E2FF, 0x61FFCA, 0x61FFCA, 0xFFCA85, 0x61FFCA, 0xFF6767, 0xF694FF, 0xC9C8CC}},
    {"synthwave-84", "SynthWave '84", D,
     {0x171520, 0x241B2F, 0x262335, 0x34294F, 0x463465, 0x495495, 0x2A2139}, {0xFFFFFF, 0xB6B1C9, 0x848BBD},
     {0xFF7EDB, 0x36F9F6, 0x03EDF9, 0x72F1B8, 0x72F1B8, 0xFEDE5D, 0xF97E72, 0xFE4450, 0xB893CE, 0xFF7EDB},
     {.keyword = 0xFEDE5D, .string = 0xFF8B39, .type = 0xFE4450, .op = 0xFEDE5D}},
    {"cobalt2", "Cobalt2", D,
     {0x0E1C27, 0x15232D, 0x193549, 0x1F4662, 0x2F5F82, 0x4E7FA3, 0x1D3C53}, {0xFFFFFF, 0xB9D4EA, 0x6E96B5},
     {0xFFC600, 0xFFC600, 0x9EFFFF, 0x80FFBB, 0x3AD900, 0xFFC600, 0xFF628C, 0xFF628C, 0xFB94FF, 0x9EFFFF},
     {.keyword = 0xFF9D00, .string = 0xA5FF90, .type = 0x80FFBB, .op = 0xFF9D00, .comment = 0x0088FF}},
    {"shades-of-purple", "Shades of Purple", D,
     {0x16162F, 0x1E1E3F, 0x2D2B55, 0x3B3869, 0x4F4B8A, 0x6C67B5, 0x353266}, {0xFFFFFF, 0xA599E9, 0x7F77C9},
     {0xFAD000, 0xFAD000, 0x9EFFFF, 0x80FFBB, 0x3AD900, 0xFAD000, 0xFF628C, 0xEC3A37, 0xFB94FF, 0x9EFFFF},
     {.keyword = 0xFF9D00, .string = 0xA5FF90, .type = 0x9EFFFF, .op = 0xFF9D00, .comment = 0xB362FF}},
    {"sonokai", "Sonokai", D,
     {0x181819, 0x222327, 0x2C2E34, 0x363944, 0x414550, 0x595F6F, 0x33353F}, {0xE2E2E3, 0xB4B6BD, 0x7F8490},
     {0x76CCE0, 0x9ED072, 0x76CCE0, 0x9ED072, 0x9ED072, 0xE7C664, 0xB39DF3, 0xFC5D7C, 0xB39DF3, 0xF39660},
     {.keyword = 0xFC5D7C, .string = 0xE7C664, .type = 0x76CCE0, .op = 0xF39660}},
    {"zenburn", "Zenburn", D,
     {0x2B2B2B, 0x383838, 0x3F3F3F, 0x4F4F4F, 0x5F5F5F, 0x6F6F6F, 0x494949}, {0xDCDCCC, 0xBFBFAF, 0x8F8F7F},
     {0xF0DFAF, 0x93E0E3, 0x8CD0D3, 0x7CB8BB, 0x8FB28F, 0xF0DFAF, 0x8CD0D3, 0xCC9393, 0x94BFF3, 0xDFAF8F},
     {.string = 0xCC9393, .type = 0x7CB8BB, .op = 0xDCDCCC, .comment = 0x7F9F7F}},
    {"tomorrow-night", "Tomorrow Night", D,
     {0x131516, 0x17191A, 0x1D1F21, 0x282A2E, 0x373B41, 0x4D5057, 0x25282B}, {0xC5C8C6, 0xA9ACA9, 0x969896},
     {0x81A2BE, 0x81A2BE, 0x8ABEB7, 0x8ABEB7, 0xB5BD68, 0xF0C674, 0xDE935F, 0xCC6666, 0xB294BB, 0xCC6666},
     {.keyword = 0xB294BB}},
    {"vitesse-dark", "Vitesse Dark", D,
     {0x0A0A0A, 0x0E0E0E, 0x121212, 0x1E1E1E, 0x2C2C2C, 0x4A4A4A, 0x181818}, {0xDBD7CA, 0xA8A498, 0x6B7A6B},
     {0x4D9375, 0x80A665, 0x5EAAB5, 0x4C9A91, 0x4D9375, 0xE6CC77, 0xC99076, 0xCB7676, 0xD9739F, 0xB8A965},
     {.string = 0xC98A7D, .type = 0x5DA994, .number = 0x4C9A91, .op = 0xCB7676}},
    {"flexoki-dark", "Flexoki Dark", D,
     {0x0B0A0A, 0x171615, 0x100F0F, 0x282726, 0x343331, 0x575653, 0x1C1B1A}, {0xCECDC3, 0x9F9D96, 0x6F6E69},
     {0x3AA99F, 0xDA702C, 0x4385BE, 0x3AA99F, 0x879A39, 0xD0A215, 0x8B7EC8, 0xD14D41, 0xCE5D97, 0x4385BE},
     {.keyword = 0x879A39, .string = 0x3AA99F}},
    // Modus Vivendi (Protesilaos Stavrou) — WCAG AAA by design.
    {"modus-vivendi", "Modus Vivendi", D,
     {0x000000, 0x0F0F0F, 0x000000, 0x2F2F2F, 0x535353, 0x646464, 0x1E1E1E}, {0xFFFFFF, 0xC6DAFF, 0x989898},
     {0xB6A0FF, 0x2FAFFF, 0x00D3D0, 0x6AE4B9, 0x44BC44, 0xD0BC00, 0xFEC43F, 0xFF5F59, 0xFEACD0, 0x79A8FF}},
    {"modus-vivendi-tinted", "Modus Vivendi Tinted", D,
     {0x05060F, 0x121428, 0x0D0E1C, 0x2B3045, 0x4A4F69, 0x61647A, 0x1D2235}, {0xFFFFFF, 0xC6DAFF, 0x989898},
     {0xB6A0FF, 0x2FAFFF, 0x00D3D0, 0x6AE4B9, 0x44BC44, 0xD0BC00, 0xFEC43F, 0xFF5F59, 0xFEACD0, 0x79A8FF}},

    // ── light ───────────────────────────────────────────────────────────────
    {"catppuccin-latte", "Catppuccin Latte", L,
     {0xDCE0E8, 0xE6E9EF, 0xEFF1F5, 0xCCD0DA, 0xBCC0CC, 0xACB0BE, 0xF7F8FA}, {0x4C4F69, 0x5C5F77, 0x8C8FA1},
     {0x8839EF, 0x1E66F5, 0x04A5E5, 0x179299, 0x40A02B, 0xDF8E1D, 0xFE640B, 0xD20F39, 0xEA76CB, 0x7287FD}},
    {"one-light", "One Light", L,
     {0xDBDBDC, 0xEAEAEB, 0xFAFAFA, 0xDBDBDC, 0xC4C4C6, 0xA0A1A7, 0xFFFFFF}, {0x383A42, 0x5C6068, 0xA0A1A7},
     {0x4078F2, 0x4078F2, 0x0184BC, 0x0184BC, 0x50A14F, 0xC18401, 0x986801, 0xE45649, 0xA626A4, 0xE45649},
     {.keyword = 0xA626A4}},
    {"github-light", "GitHub Light", L,
     {0xEAEEF2, 0xF6F8FA, 0xFFFFFF, 0xD8DEE4, 0xD0D7DE, 0xAFB8C1, 0xFFFFFF}, {0x1F2328, 0x57606A, 0x6E7781},
     {0x0969DA, 0x8250DF, 0x0550AE, 0x1B7C83, 0x1A7F37, 0x9A6700, 0x0550AE, 0xCF222E, 0xCF222E, 0x0550AE},
     {.keyword = 0xCF222E, .string = 0x0A3069, .type = 0x953800}},
    {"solarized-light", "Solarized Light", L,
     {0xDDD6C1, 0xEEE8D5, 0xFDF6E3, 0xE4DDC8, 0xD3CBB7, 0x93A1A1, 0xFFFBF0}, {0x586E75, 0x657B83, 0x93A1A1},
     {0x268BD2, 0x268BD2, 0x2AA198, 0x2AA198, 0x859900, 0xB58900, 0xCB4B16, 0xDC322F, 0xD33682, 0x6C71C4},
     {.keyword = 0x859900, .string = 0x2AA198}},
    {"gruvbox-light", "Gruvbox Light", L,
     {0xEBDBB2, 0xF2E5BC, 0xFBF1C7, 0xEBDBB2, 0xD5C4A1, 0xBDAE93, 0xF9F5D7}, {0x3C3836, 0x504945, 0x7C6F64},
     {0xAF3A03, 0x076678, 0x427B58, 0x427B58, 0x79740E, 0xB57614, 0x8F3F71, 0x9D0006, 0x8F3F71, 0x076678}},
    {"rose-pine-dawn", "Ros\u00e9 Pine Dawn", L,
     {0xEFE6DE, 0xFFFAF3, 0xFAF4ED, 0xF2E9E1, 0xDFDAD9, 0xCECACD, 0xFFFAF3}, {0x575279, 0x797593, 0x7D7890},
     {0x907AA9, 0x286983, 0x56949F, 0x56949F, 0x286983, 0xB4637A, 0xD7827E, 0xB4637A, 0xD7827E, 0x907AA9}},
    {"tokyo-night-day", "Tokyo Night Day", L,
     {0xC4C8DA, 0xD0D5E3, 0xE1E2E7, 0xC4C8DA, 0xA8AECB, 0x8990B3, 0xE9E9ED}, {0x3760BF, 0x6172B0, 0x848CB5},
     {0x2E7DE9, 0x2E7DE9, 0x007197, 0x118C74, 0x587539, 0x8C6C3E, 0xB15C00, 0xF52A65, 0x7847BD, 0x188092},
     {.keyword = 0x9854F1}},
    {"kanagawa-lotus", "Kanagawa Lotus", L,
     {0xD5CEA3, 0xE5DDB0, 0xF2ECBC, 0xE4D794, 0xC9C29A, 0xA8A280, 0xF6F0C4}, {0x545464, 0x656578, 0x8A8980},
     {0x4D699B, 0x4D699B, 0x4E8CA2, 0x597B75, 0x6F894E, 0x836F4A, 0xCC6D00, 0xC84053, 0xB35B79, 0x77713F},
     {.keyword = 0x624C83, .type = 0x597B75, .number = 0xB35B79}},
    {"everforest-light", "Everforest Light", L,
     {0xE6E2CC, 0xF4F0D9, 0xFDF6E3, 0xE6E2CC, 0xD4D0BA, 0xBDC3AF, 0xFFFBEF}, {0x5C6A72, 0x829181, 0x939F91},
     {0x8DA101, 0x8DA101, 0x3A94C5, 0x35A77C, 0x8DA101, 0xDFA000, 0xDF69BA, 0xF85552, 0xDF69BA, 0x3A94C5},
     {.keyword = 0xF85552, .string = 0x35A77C, .op = 0xF57D26}},
    {"ayu-light", "Ayu Light", L,
     {0xE7EAED, 0xF3F4F5, 0xFCFCFC, 0xE7EAED, 0xD3D6DA, 0xABB0B6, 0xFFFFFF}, {0x5C6166, 0x6C7078, 0x8A9199},
     {0xFF9940, 0xF2AE49, 0x55B4D4, 0x4CBF99, 0x86B300, 0xF2AE49, 0xA37ACC, 0xF07171, 0xE6BA7E, 0xF07171},
     {.keyword = 0xFA8D3E, .type = 0x399EE6, .op = 0xED9366}},
    {"light-owl", "Light Owl", L,
     {0xE0E0E0, 0xF0F0F0, 0xFBFBFB, 0xE0E0E0, 0xD0D0D0, 0x90A7B2, 0xFFFFFF}, {0x403F53, 0x5F6E7B, 0x989FB1},
     {0x2AA298, 0x4876D6, 0x0C969B, 0x0C969B, 0x08916A, 0xDAAA01, 0xAA0982, 0xDE3D3B, 0x994CC3, 0x0C969B},
     {.keyword = 0x994CC3, .string = 0xC96765, .type = 0x4876D6}},
    {"vscode-light", "VS Code Light", L,
     {0xE5E5E5, 0xF8F8F8, 0xFFFFFF, 0xE5E5E5, 0xCECECE, 0xA0A0A0, 0xFFFFFF}, {0x1F1F1F, 0x616161, 0x767676},
     {0x005FB8, 0x795E26, 0x0070C1, 0x267F99, 0x388A34, 0xBF8803, 0x098658, 0xCD3131, 0xAF00DB, 0x001080},
     {.keyword = 0x0000FF, .string = 0xA31515, .type = 0x267F99, .op = 0x3B3B3B, .builtin = 0x795E26, .comment = 0x008000}},
    {"tomorrow", "Tomorrow", L,
     {0xE4E4E4, 0xF3F3F3, 0xFFFFFF, 0xE0E0E0, 0xD6D6D6, 0xAFAFAF, 0xFFFFFF}, {0x4D4D4C, 0x6B6B6A, 0x8E908C},
     {0x4271AE, 0x4271AE, 0x3E999F, 0x3E999F, 0x718C00, 0xEAB700, 0xF5871F, 0xC82829, 0x8959A8, 0xC82829},
     {.keyword = 0x8959A8}},
    {"vitesse-light", "Vitesse Light", L,
     {0xECECEC, 0xF7F7F7, 0xFFFFFF, 0xEAEAEA, 0xD6D6D6, 0xA8A8A8, 0xFFFFFF}, {0x393A34, 0x5C5D56, 0xA0ADA0},
     {0x1E754F, 0x59873A, 0x2993A3, 0x2F798A, 0x1E754F, 0xBDA437, 0xA65E2B, 0xAB5959, 0xA13865, 0x998418},
     {.string = 0xB56959, .type = 0x2E8F82, .number = 0x2F798A, .op = 0xAB5959}},
    {"flexoki-light", "Flexoki Light", L,
     {0xE6E4D9, 0xF2F0E5, 0xFFFCF0, 0xE6E4D9, 0xDAD8CE, 0xB7B5AC, 0xFFFEF8}, {0x100F0F, 0x575653, 0x878580},
     {0x24837B, 0xBC5215, 0x205EA6, 0x24837B, 0x66800B, 0xAD8301, 0x5E409D, 0xAF3029, 0xA02F6F, 0x205EA6},
     {.keyword = 0x66800B, .string = 0x24837B}},
    {"modus-operandi", "Modus Operandi", L,
     {0xE0E0E0, 0xF2F2F2, 0xFFFFFF, 0xDFDFDF, 0x9F9F9F, 0x7F7F7F, 0xF8F8F8}, {0x000000, 0x193668, 0x595959},
     {0x531AB6, 0x0031A9, 0x005E8B, 0x00663F, 0x006800, 0x6F5500, 0x884900, 0xA60000, 0x8F0075, 0x3548CF}},
    {"modus-operandi-tinted", "Modus Operandi Tinted", L,
     {0xE0D9CC, 0xEFE9DD, 0xFBF7F0, 0xDFD5CF, 0xC9B9B0, 0x9F9690, 0xF7F1E8}, {0x000000, 0x193668, 0x595959},
     {0x531AB6, 0x0031A9, 0x005E8B, 0x00663F, 0x006800, 0x6F5500, 0x884900, 0xA60000, 0x8F0075, 0x3548CF}},
};

/// Names a theme used to go by (a saved setting, an init.el written earlier).
constexpr std::pair<std::string_view, std::string_view> kAliases[] = {
    {"catppuccin-mocha", "eemacs-mocha"}, {"tokyonight-night", "tokyo-night"},   {"tokyonight-storm", "tokyo-night-storm"},
    {"tokyonight-moon", "tokyo-night-moon"}, {"tokyonight-day", "tokyo-night-day"}, {"github-dark-default", "github-dark"},
    {"everforest-dark-med", "everforest-dark"}, {"doom-one-dark", "doom-one"},      {"dark-plus", "vscode-dark"},
    {"light-plus", "vscode-light"},
};

[[nodiscard]] constexpr std::uint32_t mix(std::uint32_t a, std::uint32_t b, float t) noexcept {
    const auto ch = [&](int shift) {
        const float x = static_cast<float>((a >> shift) & 0xFF), y = static_cast<float>((b >> shift) & 0xFF);
        return static_cast<std::uint32_t>(x + (y - x) * t + 0.5f) << shift;
    };
    return ch(16) | ch(8) | ch(0);
}

[[nodiscard]] std::string hex(std::uint32_t c) {
    char b[16];
    std::snprintf(b, sizeof b, "\"#%06x\"", c & 0xFFFFFF);
    return b;
}

} // namespace

std::span<const ThemeSpec> curated_themes() noexcept { return kSpecs; }

const ThemeSpec* curated_theme(std::string_view name) noexcept {
    for (const auto& [was, is] : kAliases)
        if (name == was) name = is;
    for (const auto& t : kSpecs)
        if (t.name == name) return &t;
    return nullptr;
}

namespace {
/// The whole catalogue: the themes drawn by hand, then every terminal scheme.
struct Catalogue {
    std::vector<ThemeSpec>                                 all;
    std::unordered_map<std::string_view, const ThemeSpec*> by_name;
    std::uint64_t                                          stamp = 1469598103934665603ull;
    Catalogue() {
        const auto schemes = scheme_themes();
        all.reserve(std::size(kSpecs) + schemes.size());
        all.assign(std::begin(kSpecs), std::end(kSpecs));
        all.insert(all.end(), schemes.begin(), schemes.end());
        const auto mix_in = [&](std::uint64_t x) { stamp = (stamp ^ x) * 1099511628211ull; };
        for (const auto& t : all) {
            by_name.emplace(t.name, &t);
            for (const unsigned char c : t.name) mix_in(c);
            for (const unsigned char c : t.title) mix_in(c);
            mix_in(t.dark);
            for (const std::uint32_t c : {t.bg.crust, t.bg.mantle, t.bg.base, t.bg.surface0, t.bg.surface1, t.bg.surface2, t.bg.overlay,
                                          t.ink.text, t.ink.subtext, t.ink.muted, t.hue.accent, t.hue.blue, t.hue.sky, t.hue.teal,
                                          t.hue.green, t.hue.yellow, t.hue.peach, t.hue.red, t.hue.pink, t.hue.lavender,
                                          t.syn.keyword, t.syn.function, t.syn.string, t.syn.type, t.syn.number, t.syn.op,
                                          t.syn.property, t.syn.builtin, t.syn.comment})
                mix_in(c);
        }
    }
};
[[nodiscard]] const Catalogue& catalogue() {
    static const Catalogue c;
    return c;
}
} // namespace

std::span<const ThemeSpec> theme_specs() noexcept { return catalogue().all; }
std::size_t curated_theme_count() noexcept { return std::size(kSpecs); }
std::uint64_t theme_stamp() noexcept { return catalogue().stamp; }

const ThemeSpec* theme_spec(std::string_view name) noexcept {
    for (const auto& [was, is] : kAliases)
        if (name == was) name = is;
    const auto& c = catalogue();
    const auto it = c.by_name.find(name);
    return it == c.by_name.end() ? nullptr : it->second;
}

std::string theme_lisp(const ThemeSpec& t) {
    const auto or_ = [](std::uint32_t own, std::uint32_t usual) { return own ? own : usual; };
    const std::uint32_t base = t.bg.base, text = t.ink.text, accent = t.hue.accent;
    struct Rule { const char* face; std::uint32_t fg, bg; bool has_fg, has_bg; };
    const auto fg = [](const char* f, std::uint32_t c) { return Rule{f, c, 0, true, false}; };
    const auto bg = [](const char* f, std::uint32_t c) { return Rule{f, 0, c, false, true}; };
    const auto both = [](const char* f, std::uint32_t c, std::uint32_t b) { return Rule{f, c, b, true, true}; };
    const Rule rules[] = {
        both("default", text, base),
        bg("region", mix(base, accent, t.dark ? 0.26f : 0.20f)),
        bg("hl-line", mix(base, text, 0.04f)),
        bg("cursor", accent),
        both("fringe", t.ink.muted, base),
        both("mode-line", text, mix(t.bg.mantle, accent, 0.10f)),
        both("mode-line-inactive", t.ink.subtext, t.bg.mantle),
        both("header-line", t.ink.subtext, t.bg.mantle),
        fg("vertical-border", t.bg.surface0),
        fg("line-number", mix(base, t.ink.muted, 0.75f)),
        fg("line-number-current-line", accent),
        both("isearch", text, mix(base, t.hue.peach, t.dark ? 0.55f : 0.45f)),
        bg("lazy-highlight", mix(base, t.hue.yellow, 0.2f)),
        bg("show-paren-match", mix(base, t.hue.teal, 0.33f)),
        bg("highlight", mix(t.bg.overlay, text, 0.06f)),
        bg("trailing-whitespace", mix(base, t.hue.red, 0.30f)),
        fg("fill-column-indicator", mix(base, text, 0.07f)),
        fg("minibuffer-prompt", accent),
        fg("link", t.hue.sky),
        fg("shadow", t.ink.muted),
        fg("error", t.hue.red),
        fg("warning", t.hue.yellow),
        fg("success", t.hue.green),
        fg("font-lock-keyword-face", or_(t.syn.keyword, accent)),
        fg("font-lock-type-face", or_(t.syn.type, t.hue.yellow)),
        fg("font-lock-function-name-face", or_(t.syn.function, t.hue.blue)),
        fg("font-lock-string-face", or_(t.syn.string, t.hue.green)),
        fg("font-lock-number-face", or_(t.syn.number, t.hue.peach)),
        fg("font-lock-comment-face", or_(t.syn.comment, t.ink.muted)),
        fg("font-lock-doc-face", or_(t.syn.comment, t.ink.muted)),
        fg("font-lock-constant-face", or_(t.syn.number, t.hue.peach)),
        fg("font-lock-builtin-face", or_(t.syn.builtin, t.hue.red)),
        fg("font-lock-preprocessor-face", t.hue.pink),
        fg("font-lock-variable-name-face", or_(t.syn.property, t.hue.lavender)),
        fg("font-lock-property-name-face", or_(t.syn.property, t.hue.lavender)),
        fg("font-lock-operator-face", or_(t.syn.op, t.hue.sky)),
        fg("font-lock-punctuation-face", mix(t.ink.subtext, t.ink.muted, 0.5f)),
        fg("ansi-color-black", t.ink.muted), fg("ansi-color-red", t.hue.red), fg("ansi-color-green", t.hue.green),
        fg("ansi-color-yellow", t.hue.yellow), fg("ansi-color-blue", t.hue.blue), fg("ansi-color-magenta", t.hue.pink),
        fg("ansi-color-cyan", t.hue.sky), fg("ansi-color-white", text),
    };
    const std::string n(t.name);
    std::string s = ";;; " + n + "-theme.el --- eemacs theme  -*- lexical-binding: t -*-\n"
                    ";; Generated by eemacs from its theme catalogue; loads in GNU Emacs too.\n\n"
                    "(deftheme " + n + " \"" + std::string(t.title) + ", as eemacs draws it.\")\n\n"
                    "(custom-theme-set-faces\n '" + n + "\n";
    for (const Rule& r : rules) {
        s += " '(" + std::string(r.face) + " ((t (";
        if (r.has_fg) s += ":foreground " + hex(r.fg);
        if (r.has_fg && r.has_bg) s += ' ';
        if (r.has_bg) s += ":background " + hex(r.bg);
        s += "))))\n";
    }
    return s + ")\n\n(provide-theme '" + n + ")\n";
}

bool write_theme_files(const std::filesystem::path& dir) {
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    if (ec) return false;
    // the catalogue as one number: files are rewritten only when it changed.
    // From the themes' colours, not the files' text (making 700 texts to find
    // nothing changed was most of a start), and one file's text, which changes
    // whenever what a colour paints does.
    const auto specs = theme_specs();
    std::uint64_t h = theme_stamp();
    for (const unsigned char c : theme_lisp(specs.front())) h = (h ^ c) * 1099511628211ull;
    const std::string stamp = std::to_string(h);
    {
        std::ifstream in(dir / ".catalogue");
        std::string old((std::istreambuf_iterator<char>(in)), {});
        if (old == stamp) return true;
    }
    for (const auto& t : specs) {
        const auto path = dir / (std::string(t.name) + "-theme.el");
        // atomically: another eemacs may be loading this file right now
        const auto tmp = path.string() + "." + std::to_string(::getpid()) + ".tmp";
        {
            std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
            out << theme_lisp(t);
            if (!out) return false;
        }
        std::filesystem::rename(tmp, path, ec);
        if (ec) { std::filesystem::remove(tmp, ec); return false; }
    }
    std::ofstream(dir / ".catalogue") << stamp;
    return true;
}

} // namespace eemacs::core
