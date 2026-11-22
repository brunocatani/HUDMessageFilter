#include "PCH.h"
#include <ShlObj.h>
#include <spdlog/sinks/basic_file_sink.h>

#include <array>
#include <cstring>

namespace
{
    // Every HUD message line (Debug.Notification, item added, a mod's "installed" line, the radio's "signal found")
    // reaches the HUD as a ShowHUDMessageEvent sent through BSTEventSource<ShowHUDMessageEvent>::Notify. Fallout4VR.exe
    // 1.2.72.0 sends that event from exactly three places, all into the Notify at kNotify: SendHUDMessage::ShowHUDMessage
    // (CALL at kShowSite), its radio-icon variant used for "%s signal found." (CALL at kRadioSite) and a third sender
    // that tail-calls it (JMP at kTailSite). Each is redirected to droppedNotify, so no HUD message line is shown.
    // Quest, location and level-up notices use other events and are not affected. RVAs and bytes from ghidra_fo4vr and
    // the unpacked exe.
    constexpr std::uintptr_t kNotify = 0xAFEDC0;
    constexpr std::array<std::uint8_t, 12> kNotifyBytes{ 0x48, 0x89, 0x54, 0x24, 0x10, 0x57, 0x41, 0x54, 0x48, 0x83, 0xEC, 0x78 };
    constexpr std::uintptr_t kShowSite = 0xAFBE88;   // E8 rel32
    constexpr std::uintptr_t kRadioSite = 0xAFD057;  // E8 rel32
    constexpr std::uintptr_t kTailSite = 0xAFDCBF;   // E9 rel32

    // ShowHUDMessageEvent as SendHUDMessage builds it (FUN_140a318b0): message and sound strings, then three flags.
    struct ShowHUDMessageEvent
    {
        RE::BSFixedString message;  // 00
        RE::BSFixedString sound;    // 08
    };

    std::uintptr_t live(std::uintptr_t a_rva) { return REL::Module::get().base() + a_rva; }

    // Runs on whichever thread sends the message (the game thread, or a Papyrus VM thread for Debug.Notification);
    // it only logs, through spdlog's thread-safe sink, so the log still shows what the HUD would have said.
    void droppedNotify(void*, const ShowHUDMessageEvent* a_event) noexcept
    {
        try {
            spdlog::info("hidden: {}", a_event ? a_event->message.c_str() : "");
        } catch (...) {
        }
    }

    bool siteTargets(std::uintptr_t a_site, std::uint8_t a_opcode, std::uintptr_t a_target)
    {
        const auto* bytes = reinterpret_cast<const std::uint8_t*>(a_site);
        std::int32_t displacement{};
        std::memcpy(&displacement, bytes + 1, sizeof(displacement));
        return bytes[0] == a_opcode && a_site + 5 + displacement == a_target;
    }

    bool installFilter()
    {
        const auto notify = live(kNotify);
        if (std::memcmp(reinterpret_cast<const void*>(notify), kNotifyBytes.data(), kNotifyBytes.size()) != 0) {
            spdlog::error("ShowHUDMessageEvent Notify at {:X} differs; filter not installed", kNotify);
            return false;
        }
        if (!siteTargets(live(kShowSite), 0xE8, notify) || !siteTargets(live(kRadioSite), 0xE8, notify) ||
            !siteTargets(live(kTailSite), 0xE9, notify)) {
            spdlog::error("a ShowHUDMessageEvent call site differs; filter not installed");
            return false;
        }
        auto& trampoline = F4SE::GetTrampoline();
        trampoline.write_call<5>(live(kShowSite), &droppedNotify);
        trampoline.write_call<5>(live(kRadioSite), &droppedNotify);
        trampoline.write_branch<5>(live(kTailSite), &droppedNotify);
        spdlog::info("filter installed: HUD message lines are hidden");
        return true;
    }

    void initializeLog()
    {
        wchar_t documents[MAX_PATH]{};
        if (FAILED(SHGetFolderPathW(nullptr, CSIDL_MYDOCUMENTS, nullptr, SHGFP_TYPE_CURRENT, documents))) {
            throw std::runtime_error("Documents folder is unavailable");
        }
        const auto directory = std::filesystem::path(documents) / L"My Games" / L"Fallout4VR" / L"F4SE";
        std::filesystem::create_directories(directory);
        auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>((directory / L"HUDMessageFilter.log").string(), true);
        auto logger = std::make_shared<spdlog::logger>("HUDMessageFilter", std::move(sink));
        logger->set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%l] %v");
        logger->flush_on(spdlog::level::info);
        spdlog::set_default_logger(std::move(logger));
    }
}

// Query rejects the editor and anything but Fallout4VR.exe 1.2.72.0 (the module version, never
// QueryInterface::RuntimeVersion(), which reports F4SEVR's flat-compatibility value).
extern "C" __declspec(dllexport) bool F4SEAPI F4SEPlugin_Query(
    const F4SE::QueryInterface* query, F4SE::PluginInfo* info) noexcept
{
    try {
        if (!query || !info) {
            return false;
        }
        initializeLog();
        info->infoVersion = F4SE::PluginInfo::kVersion;
        info->name = "HUDMessageFilter";
        info->version = 1;
        if (query->IsEditor() || !REL::Module::IsVR() ||
            REL::Module::get().version() != F4SE::RUNTIME_VR_1_2_72) {
            spdlog::error("Fallout4VR.exe 1.2.72.0 is required");
            return false;
        }
        spdlog::info("Query complete");
        return true;
    } catch (...) {
        return false;
    }
}

extern "C" __declspec(dllexport) bool F4SEAPI F4SEPlugin_Load(const F4SE::LoadInterface* load) noexcept
{
    try {
        if (!load) {
            return false;
        }
        F4SE::Init(load, false);
        F4SE::AllocTrampoline(64);
        if (!installFilter()) {
            return false;
        }
        spdlog::info("Load complete");
        return true;
    } catch (...) {
        return false;
    }
}
