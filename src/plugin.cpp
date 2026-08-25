#include <unordered_set>

std::unordered_map<FormID, std::unordered_set<int>> data;
const std::filesystem::path basePath{"Data/AutoExec/Quests/"};
RE::BSScript::Internal::VirtualMachine* vm;
RE::BSScript::IObjectHandlePolicy* policy;
TESQuest* autoExecQuest;

void ExecuteCommand(StaticFunctionTag*, BSFixedString a_command) { Console::ExecuteCommand(a_command.c_str()); }

std::vector<std::string> ReadFileLines(StaticFunctionTag*, std::string a_fileName) {
    std::vector<std::string> lines;
    if (!std::filesystem::exists(a_fileName) || !std::filesystem::is_regular_file(a_fileName)) return lines;
    std::filesystem::path filePath(a_fileName);
    if (filePath.extension().empty()) filePath += ".txt";
    std::ifstream file(filePath);
    std::string line;
    while (std::getline(file, line)) lines.push_back(line);
    return lines;
}

void RunBatchFile(std::string fileName) {
    RE::VMHandle handle = policy->GetHandleForObject(autoExecQuest->GetFormType(), autoExecQuest);
    if (handle == policy->EmptyHandle()) return;

    RE::BSFixedString scriptName = "AutoExec_Script";
    RE::BSFixedString functionName = "ParseFile";

    RE::BSTSmartPointer<RE::BSScript::Object> papyrusObject;
    RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> resultCallback;

    if (!vm->FindBoundObject(handle, scriptName.c_str(), papyrusObject)) {
        return;
    }

    // prepare arguments (here: one string)
    auto args = RE::MakeFunctionArguments(std::move(fileName));

    vm->DispatchMethodCall1(papyrusObject, functionName, args, resultCallback);
}

class MySink : public BSTEventSink<TESQuestStageEvent> {
    BSEventNotifyControl ProcessEvent(const TESQuestStageEvent* event,
                                      BSTEventSource<TESQuestStageEvent>* source) override {
        if (event && event->formID) {
            auto lookup = data.find(event->formID);
            if (lookup != data.end() && lookup->second.contains(event->stage)) {
                if (auto form = TESForm::LookupByID<TESQuest>(event->formID);
                    form) {  // this is already validated, but couldn't hurt!
                    std::filesystem::path stageCommand =
                        basePath / form->GetFormEditorID() / (std::to_string(event->stage) + ".txt");
                    if (std::filesystem::exists(stageCommand)) {
                        RunBatchFile(stageCommand.string());
                    }
                }
            }
        }
        return BSEventNotifyControl::kContinue;
    }
};

void FindQuestBatFiles() {
    if (!std::filesystem::exists(basePath)) return;
    for (auto& dir : std::filesystem::directory_iterator(basePath)) {
        if (!dir.is_directory()) continue;
        const std::string editorID = dir.path().filename().string();
        TESQuest* quest = TESForm::LookupByEditorID<TESQuest>(editorID);
        if (!quest) continue;
        for (const auto& file : std::filesystem::directory_iterator(dir.path())) {
            if (file.is_directory() || file.path().extension() != ".txt") continue;
            auto fileName = file.path().stem().string();
            if (!fileName.empty() &&
                     std::all_of(fileName.begin(), fileName.end(), [](unsigned char c) { return std::isdigit(c); })) {
                data[quest->GetFormID()].insert(std::stoi(fileName));
            }
        }
    }
}

void Setup() {
    FindQuestBatFiles();
    if (!data.empty()) {
        vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
        if (!vm) return;  // overcautios I think?
        policy = vm->GetObjectHandlePolicy();
        if (!policy) return;
        autoExecQuest = TESForm::LookupByEditorID<TESQuest>("AutoExec");
        if (!autoExecQuest) return;

        static MySink theSink;
        ScriptEventSourceHolder::GetSingleton()->AddEventSink < TESQuestStageEvent>(&theSink);
    }
}

bool PapyrusBinder(RE::BSScript::IVirtualMachine* vm) {
    std::string_view script = "AutoExec_Utils"sv;

    vm->RegisterFunction("ReadFileLines", script, ReadFileLines);
    vm->RegisterFunction("ExecuteCommand", script, ExecuteCommand);

    return false;
}

SKSEPluginLoad(const SKSE::LoadInterface* skse) {
    SKSE::Init(skse);

    SKSE::GetPapyrusInterface()->Register(PapyrusBinder);

    SKSE::GetMessagingInterface()->RegisterListener([](SKSE::MessagingInterface::Message* message) {
        if (message->type == SKSE::MessagingInterface::kDataLoaded) {
            Setup();
        }
    });

    return true;
}