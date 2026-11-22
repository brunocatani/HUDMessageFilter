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

    // HUD parts hidden by scaling them to 0, the edit HUIDE VR makes in its loose meshes, done at runtime because loose
    // copies of these meshes do not replace Fallout4_VR - Main.ba2's. compass_GRP is in world_HMD_status.nif (the
    // compass); world_HMD_info.nif holds one panel per HUD element: quest_:0 (quest started / completed / objective
    // notices with their Vault Boy), questAnim__:0 (the quest animation) and message_:0 (notifications and tutorial
    // help messages). Both meshes hang under the player's HMD nodes (world_HMD_info.nif under uprightHmdNode's lag
    // node); nothing resets these scales, so setting them each time the HMD HUD menus open or a load ends keeps the
    // parts hidden.
    constexpr std::array<std::string_view, 4> kHiddenParts{ "compass_GRP", "quest_:0", "questAnim__:0", "message_:0" };
    constexpr int kSearchDepth = 10;
    std::array<bool, kHiddenParts.size()> s_missingLogged{};  // game thread only (hideParts runs as an F4SE task)

    RE::NiAVObject* findObject(RE::NiAVObject* a_object, std::string_view a_name, int a_depth)
    {
        if (!a_object) {
            return nullptr;
        }
        if (const char* name = a_object->name.c_str(); name && a_name == name) {
            return a_object;
        }
        auto* node = a_object->IsNode();
        if (!node || a_depth == 0) {
            return nullptr;
        }
        for (auto& child : node->GetRuntimeData().children) {
            if (auto* found = findObject(child.get(), a_name, a_depth - 1)) {
                return found;
            }
        }
        return nullptr;
    }

    void hideParts()
    {
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player) {
            return;
        }
        for (std::size_t i = 0; i < kHiddenParts.size(); ++i) {
            RE::NiAVObject* part = findObject(player->vrNodes.uprightHmdNode, kHiddenParts[i], kSearchDepth);
            if (!part) {
                part = findObject(player->vrNodes.hmdNode, kHiddenParts[i], kSearchDepth);
            }
            if (!part) {
                if (!s_missingLogged[i]) {
                    s_missingLogged[i] = true;
                    spdlog::warn("{} not found under the HMD nodes yet", kHiddenParts[i]);
                }
                continue;
            }
            if (part->local.scale != 0.0F) {
                part->local.scale = 0.0F;
                spdlog::info("{} hidden", kHiddenParts[i]);
            }
        }
    }

    class HudMenuSink final : public RE::BSTEventSink<RE::MenuOpenCloseEvent>
    {
    public:
        RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent& a_event, RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
        {
            const bool hudOpened = a_event.opening && (a_event.menuName == "WSHMDHUDInfo" || a_event.menuName == "WSHMDHUDStatus" ||
                                                          a_event.menuName == "HUDMenu");
            const bool loadEnded = !a_event.opening && a_event.menuName == "LoadingMenu";
            if (hudOpened || loadEnded) {
                if (const auto* tasks = F4SE::GetTaskInterface()) {
                    tasks->AddTask([] { hideParts(); });
                }
            }
            return RE::BSEventNotifyControl::kContinue;
        }
    };
    HudMenuSink s_hudMenuSink;

    void F4SEAPI onMessage(F4SE::MessagingInterface::Message* a_message) noexcept
    {
        if (a_message && a_message->type == F4SE::MessagingInterface::kGameDataReady) {
            if (auto* ui = RE::UI::GetSingleton()) {
                ui->RegisterSink<RE::MenuOpenCloseEvent>(&s_hudMenuSink);
                spdlog::info("HUD parts: watching the HUD menus");
            } else {
                spdlog::error("HUD parts: no UI; compass and quest animation stay visible");
            }
        }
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
        const auto* messaging = F4SE::GetMessagingInterface();
        if (!messaging || !messaging->RegisterListener(onMessage)) {
            spdlog::error("F4SE message registration failed; compass and quest animation stay visible");
        }
        spdlog::info("Load complete");
        return true;
    } catch (...) {
        return false;
    }
}
