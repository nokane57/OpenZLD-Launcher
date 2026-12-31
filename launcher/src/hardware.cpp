#include "hardware.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <format>
#include <sstream>
#include <stdexcept>
#include <thread>
#ifdef _WIN32
#include <d3d11.h>
#include <d3d12.h>
#include <d3dcompiler.h>
#include <dxgi.h>
#include <windows.h>
#include <wrl/client.h>
#endif

namespace ozld::launcher {

#ifdef _WIN32
namespace {
using Microsoft::WRL::ComPtr;

std::string text_of(const wchar_t* wide) {
    std::string out(size_t(std::max(1, WideCharToMultiByte(CP_UTF8, 0, wide, -1, nullptr, 0, nullptr, nullptr))) - 1, 0);
    WideCharToMultiByte(CP_UTF8, 0, wide, -1, out.data(), int(out.size()) + 1, nullptr, nullptr);
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

// Dessine des carrés de 2048 points de côté, huit lectures de texture par point et un mélange : à peu près le travail d'une image du jeu.
// La carte dort quand on arrive : la mesure dure le temps qu'elle prenne sa vitesse, et la meilleure série compte.
double measure(IDXGIAdapter1* adapter) {
    static const char* const kShader = R"(
Texture2D t : register(t0); SamplerState s : register(s0);
struct V { float4 at : SV_Position; float2 uv : UV; };
V vs(uint i : SV_VertexID) { V o; o.uv = float2(i << 1 & 2, i & 2); o.at = float4(o.uv * float2(2, -2) + float2(-1, 1), 0, 1); return o; }
float4 ps(V v) : SV_Target { float4 c = 0; for (int i = 0; i < 8; i++) c += t.SampleLevel(s, v.uv * (1 + i * 0.31) + c.xy * 0.01, 0); return float4(c.rgb / 8, 0.5); }
)";
    constexpr UINT kSide = 2048, kTexture = 512;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    if (FAILED(D3D11CreateDevice(adapter, D3D_DRIVER_TYPE_UNKNOWN, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &context))) return 0;
    ComPtr<ID3DBlob> vs, ps;
    if (FAILED(D3DCompile(kShader, std::strlen(kShader), nullptr, nullptr, nullptr, "vs", "vs_4_0", 0, 0, &vs, nullptr)) ||
        FAILED(D3DCompile(kShader, std::strlen(kShader), nullptr, nullptr, nullptr, "ps", "ps_4_0", 0, 0, &ps, nullptr))) return 0;
    ComPtr<ID3D11VertexShader> vertex;
    ComPtr<ID3D11PixelShader> pixel;
    ComPtr<ID3D11Texture2D> target, source;
    ComPtr<ID3D11RenderTargetView> view;
    ComPtr<ID3D11ShaderResourceView> read;
    ComPtr<ID3D11SamplerState> sampler;
    ComPtr<ID3D11BlendState> blend;
    ComPtr<ID3D11Query> clock, begin, end;
    D3D11_TEXTURE2D_DESC d{kSide, kSide, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, {1, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET, 0, 0};
    if (FAILED(device->CreateTexture2D(&d, nullptr, &target)) || FAILED(device->CreateRenderTargetView(target.Get(), nullptr, &view))) return 0;
    std::vector<uint32_t> noise(kTexture * kTexture);
    uint32_t seed = 1;
    for (auto& v : noise) v = seed = seed * 1664525u + 1013904223u;
    const D3D11_SUBRESOURCE_DATA pixels{noise.data(), kTexture * 4, 0};
    d.Width = d.Height = kTexture, d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    if (FAILED(device->CreateTexture2D(&d, &pixels, &source)) || FAILED(device->CreateShaderResourceView(source.Get(), nullptr, &read))) return 0;
    D3D11_SAMPLER_DESC sd{};
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR, sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_WRAP, sd.MaxLOD = D3D11_FLOAT32_MAX;
    D3D11_BLEND_DESC bd{};
    bd.RenderTarget[0] = {TRUE, D3D11_BLEND_SRC_ALPHA, D3D11_BLEND_INV_SRC_ALPHA, D3D11_BLEND_OP_ADD, D3D11_BLEND_ONE, D3D11_BLEND_ZERO, D3D11_BLEND_OP_ADD, D3D11_COLOR_WRITE_ENABLE_ALL};
    const D3D11_QUERY_DESC disjoint{D3D11_QUERY_TIMESTAMP_DISJOINT, 0}, stamp{D3D11_QUERY_TIMESTAMP, 0};
    if (FAILED(device->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr, &vertex)) ||
        FAILED(device->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(), nullptr, &pixel)) ||
        FAILED(device->CreateSamplerState(&sd, &sampler)) || FAILED(device->CreateBlendState(&bd, &blend)) ||
        FAILED(device->CreateQuery(&disjoint, &clock)) || FAILED(device->CreateQuery(&stamp, &begin)) || FAILED(device->CreateQuery(&stamp, &end))) return 0;
    const D3D11_VIEWPORT port{0, 0, float(kSide), float(kSide), 0, 1};
    context->OMSetRenderTargets(1, view.GetAddressOf(), nullptr), context->OMSetBlendState(blend.Get(), nullptr, ~0u), context->RSSetViewports(1, &port);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST), context->VSSetShader(vertex.Get(), nullptr, 0), context->PSSetShader(pixel.Get(), nullptr, 0);
    context->PSSetShaderResources(0, 1, read.GetAddressOf()), context->PSSetSamplers(0, 1, sampler.GetAddressOf());

    double best = 0;
    UINT draws = 4;
    const ULONGLONG start = GetTickCount64();
    while (GetTickCount64() - start < 600) {
        context->Begin(clock.Get()), context->End(begin.Get());
        for (UINT i = 0; i < draws; i++) context->Draw(3, 0);
        context->End(end.Get()), context->End(clock.Get()), context->Flush();
        D3D11_QUERY_DATA_TIMESTAMP_DISJOINT rate{};
        UINT64 from = 0, to = 0;
        const auto wait = [&](ID3D11Query* q, void* out, UINT size) {
            HRESULT r;
            while ((r = context->GetData(q, out, size, 0)) == S_FALSE && GetTickCount64() - start < 3000) std::this_thread::sleep_for(std::chrono::milliseconds(1));
            return r == S_OK;
        };
        if (!wait(clock.Get(), &rate, sizeof(rate)) || !wait(begin.Get(), &from, sizeof(from)) || !wait(end.Get(), &to, sizeof(to))) break;
        if (rate.Disjoint || to <= from || !rate.Frequency) continue;
        const double seconds = double(to - from) / double(rate.Frequency);
        if (seconds > 0.002) best = std::max(best, double(kSide) * kSide * draws / seconds / 1e9);
        if (seconds < 0.02) draws = std::min(draws * 2, 2048u); // séries d'une vingtaine de millisecondes : assez longues, jamais bloquantes
    }
    return best;
}

// La même question que le moteur, posée à Direct3D 12. Chargé à la demande : le launcher marche sans lui.
int traces_rays(IDXGIAdapter1* adapter) {
    const HMODULE dll = LoadLibraryExW(L"d3d12.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!dll) return 0;
    const auto create = reinterpret_cast<PFN_D3D12_CREATE_DEVICE>(reinterpret_cast<void*>(GetProcAddress(dll, "D3D12CreateDevice")));
    ComPtr<ID3D12Device> device;
    if (!create || FAILED(create(adapter, D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(&device)))) return 0;
    D3D12_FEATURE_DATA_D3D12_OPTIONS5 can{};
    D3D12_FEATURE_DATA_SHADER_MODEL model{D3D_SHADER_MODEL_6_5};
    return SUCCEEDED(device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS5, &can, sizeof(can))) && can.RaytracingTier >= D3D12_RAYTRACING_TIER_1_1 &&
           SUCCEEDED(device->CheckFeatureSupport(D3D12_FEATURE_SHADER_MODEL, &model, sizeof(model))) && model.HighestShaderModel >= D3D_SHADER_MODEL_6_5;
}
} // namespace

Hardware detect() {
    Hardware pc;
    pc.threads = int(std::thread::hardware_concurrency());
    MEMORYSTATUSEX memory{sizeof(memory)};
    if (GlobalMemoryStatusEx(&memory)) pc.memory = int(memory.ullTotalPhys >> 20);
    wchar_t name[128]{};
    DWORD size = sizeof(name) - 2;
    if (RegGetValueW(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", L"ProcessorNameString", RRF_RT_REG_SZ, nullptr, name, &size) == ERROR_SUCCESS)
        pc.processor = text_of(name);
    // La même carte que RT64 : celle qui a le plus de mémoire à elle.
    ComPtr<IDXGIFactory1> factory;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) return pc;
    ComPtr<IDXGIAdapter1> chosen, adapter;
    SIZE_T most = 0;
    for (UINT i = 0; factory->EnumAdapters1(i, adapter.ReleaseAndGetAddressOf()) == S_OK; i++) {
        DXGI_ADAPTER_DESC1 d{};
        if (FAILED(adapter->GetDesc1(&d)) || d.Flags & (DXGI_ADAPTER_FLAG_REMOTE | DXGI_ADAPTER_FLAG_SOFTWARE) || (chosen && d.DedicatedVideoMemory <= most)) continue;
        chosen = adapter, most = d.DedicatedVideoMemory, pc.graphics = text_of(d.Description), pc.video_memory = int(most >> 20);
    }
    if (chosen) pc.speed = measure(chosen.Get()), pc.rays = traces_rays(chosen.Get());
    return pc;
}
#else
Hardware detect() { // à écrire pour Linux : sans mesure, aucun réglage n'est conseillé
    Hardware pc;
    pc.threads = int(std::thread::hardware_concurrency());
    return pc;
}
#endif

std::string Hardware::signature() const { return std::format("{} / {} x {} / {}", graphics, width, height, rate); }

Hardware parse_hardware(const std::string& text) {
    std::vector<std::string> p;
    std::stringstream all(text);
    for (std::string item; std::getline(all, item, '|');) p.push_back(item);
    if (p.size() != 9 && p.size() != 10) throw std::runtime_error("matériel incomplet : " + text);
    return {p[0], std::stoi(p[1]), std::stod(p[2]), p[3], std::stoi(p[4]), std::stoi(p[5]), std::stoi(p[6]), std::stoi(p[7]), std::stoi(p[8]), p.size() > 9 ? std::stoi(p[9]) : -1};
}

// ---------------------------------------------------------------- réglages conseillés

namespace {
// Relevé sur une RTX 5060 (34 milliards de points par seconde), scène du titre, d'après son occupation. En 8K elle n'affiche pourtant que 110 images
// par seconde quand ce compte en promet le triple : on ne lui demande donc que le tiers de sa vitesse. Aucune autre carte n'a été essayée.
constexpr double kBase = 2.6, kLook = 0.3, kShade = 0.4, kSun = 0.6, kSample = 1.8, kImage = 5e6, kBudget = 0.35;
// Lancer de rayons, sur la même carte : 2,3 ms par image en 4K, 12 ms avec les ombres au plus haut, d'après ses horloges.
constexpr double kRays = 10, kFullRays = 45;
// Travail d'un point d'une image du jeu, compté en points de `measure`.
double cost(const Settings& s) {
    return kBase + (s.realism >= 1 ? kLook : 0) + (s.realism >= 2 ? kShade : 0) + (s.realism >= 3 ? kSun : 0) + (s.realism >= 3 && s.rays ? s.ray_shadows == 3 ? kFullRays : kRays : 0) + kSample * std::max(0, s.msaa - 1);
}
int frames(const Settings& s) { return s.fps ? s.fps : 20; }

// Mémoire de la carte, en Mo : les images de travail (couleur, profondeur, multipliées par l'anticrénelage) et celles ajoutées entre deux
// images du jeu. Un pack de textures se loge dans ce que `advise` laisse libre.
double memory(const Hardware& pc, const Settings& s) {
    const double lines = s.lines(pc.height), points = lines * lines * pc.width / pc.height;
    return points * (3 * 12 * std::max(1, s.msaa) + 8 * (frames(s) / 17. + 2)) / 1e6;
}
} // namespace

double load(const Hardware& pc, const Settings& s) {
    const double lines = s.lines(pc.height), points = lines * lines * pc.width / pc.height;
    return (points * cost(s) + kImage) * frames(s) / (pc.speed * 1e9);
}

std::optional<Settings> advise(const Hardware& pc, const Settings& now) {
    if (!pc.known()) return {};
    Settings s = now;
    s.fullscreen = true, s.wide = pc.width * 3 > pc.height * 4, s.smooth_edges = true;
    if (s.wide) s.width = 1600, s.height = 900; // la fenêtre, si le joueur quitte le plein écran
    else s.width = 1280, s.height = 960;

    // « Nouvelle génération » change l'aspect du jeu : elle n'est jamais proposée, mais elle est gardée si le joueur l'a choisie.
    // Du plus beau au plus léger. Une image fluide passe avant une image plus fine : on ne descend sous la cadence de l'écran que si rien
    // d'acceptable n'y tient.
    struct Step { int scale, msaa, realism; };
    constexpr std::array<Step, 10> steps{{{200, 4, 2}, {150, 4, 2}, {125, 4, 2}, {100, 4, 2}, {100, 2, 2}, {100, 0, 2}, {100, 0, 1}, {75, 0, 1}, {50, 0, 1}, {50, 0, 0}}};
    constexpr size_t kFine = 6, kFair = 8; // jusqu'où descendre à la cadence de l'écran, puis à 60
    const int screen = std::max(30, pc.rate + 1); // 59 et 143 images par seconde se lisent 60 et 144
    int rate = 30;
    for (const int r : kFrameRates) if (r != kUnlimited && r <= screen) rate = std::max(rate, r);
    if (pc.threads && pc.threads < 4) rate = std::min(rate, 60); // les images ajoutées se préparent sur le processeur
    // Carte sans mémoire à elle : elle prend sur celle du PC, dont on laisse les trois quarts.
    const double room = std::max(pc.video_memory * 0.6, pc.memory * 0.25 * (pc.video_memory < 1024));
    const auto fits = [&](int fps, const Step& step) {
        s.fps = fps, s.scale = std::min(step.scale, max_scale(pc.height)), s.msaa = step.msaa, s.realism = step.realism == 2 && now.realism == 3 ? 3 : step.realism;
        return load(pc, s) <= kBudget && memory(pc, s) <= room;
    };
    for (size_t i = 0; i < kFine; i++) if (fits(rate, steps[i])) return s;
    for (size_t i = 0; i < kFair && rate > 60; i++) if (fits(60, steps[i])) return s;
    for (size_t i = kFine; i < kFair; i++) if (fits(std::min(rate, 60), steps[i])) return s;
    for (const auto& step : steps) if (fits(30, step)) return s;
    s.fps = 0; // en dernier recours, les images du jeu et rien d'autre
    return s;
}

std::vector<std::string> differences(const Settings& from, const Settings& to) {
    std::vector<std::string> out;
    const auto line = [&](const char* name, const std::string& a, const std::string& b) { if (a != b) out.push_back(std::format("{} : {} → {}", name, a, b)); };
    const auto look = [](const Settings& s) { return std::string(std::array{"d'origine", "naturel", "réaliste", "nouvelle génération"}[size_t(std::clamp(s.realism, 0, 3))]); };
    const auto rate = [](const Settings& s) { return s.fps == 0 ? std::string("celles du jeu") : s.fps == kUnlimited ? "illimité" : std::to_string(s.fps); };
    const auto soft = [](const Settings& s) { return s.msaa ? std::format("{}x", s.msaa) : std::string("aucun"); };
    const auto api = [](const Settings& s) { return std::string(s.graphics_api == "d3d12" ? "Direct3D 12" : s.graphics_api == "vulkan" ? "Vulkan" : "automatique"); };
    line("Affichage", from.fullscreen ? "plein écran" : "fenêtre", to.fullscreen ? "plein écran" : "fenêtre");
    line("Format", from.wide ? "grand écran" : "4:3", to.wide ? "grand écran" : "4:3");
    line("Images par seconde", rate(from), rate(to));
    line("Échelle du rendu", std::format("{} %", from.scale), std::format("{} %", to.scale));
    line("Rendu", look(from), look(to));
    line("Anticrénelage", soft(from), soft(to));
    line("Contours lissés", from.smooth_edges ? "oui" : "non", to.smooth_edges ? "oui" : "non");
    line("Interface graphique", api(from), api(to));
    return out;
}

} // namespace ozld::launcher
