#include "process.hpp"
#include <stdexcept>
#ifdef _WIN32
#include <windows.h>
#else
#include <csignal>
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace ozld {

#ifdef _WIN32
struct Process::Impl {
    HANDLE process = nullptr, job = nullptr;
    std::optional<int> code;
};

// Règles de CommandLineToArgvW : les barres obliques inverses ne comptent que devant un guillemet.
static std::wstring quoted(const std::wstring& s) {
    std::wstring out = L"\"";
    size_t slashes = 0;
    for (const wchar_t c : s) {
        if (c == L'\\') { slashes++; continue; }
        out.append(c == L'"' ? slashes * 2 + 1 : slashes, L'\\');
        slashes = 0;
        out += c;
    }
    return out.append(slashes * 2, L'\\') + L'"';
}

Process::Process(const fs::path& program, const std::vector<std::string>& args, const fs::path& directory, const fs::path& log, const std::string& input) : impl_(new Impl) {
    std::wstring line = quoted(program.wstring());
    for (auto& a : args) line += L" " + quoted(from_utf8(a).wstring());
    fs::create_directories(log.parent_path());
    SECURITY_ATTRIBUTES inherit{sizeof(inherit), nullptr, TRUE};
    const HANDLE out = CreateFileW(log.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_DELETE, &inherit, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (out == INVALID_HANDLE_VALUE) throw std::runtime_error("journal impossible à écrire : " + utf8(log));
    HANDLE nothing = INVALID_HANDLE_VALUE, feed = nullptr;
    if (input.empty()) nothing = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &inherit, OPEN_EXISTING, 0, nullptr);
    else if (CreatePipe(&nothing, &feed, &inherit, 65536)) SetHandleInformation(feed, HANDLE_FLAG_INHERIT, 0);
    else { CloseHandle(out); throw std::runtime_error("lancement impossible : " + utf8(program)); }
    STARTUPINFOW start{};
    start.cb = sizeof(start), start.dwFlags = STARTF_USESTDHANDLES, start.hStdInput = nothing, start.hStdOutput = start.hStdError = out;
    PROCESS_INFORMATION info{};
    // Suspendu le temps d'entrer dans le groupe : ses propres sous-programmes en feront ainsi toujours partie.
    const BOOL ok = CreateProcessW(nullptr, line.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED, nullptr, directory.c_str(), &start, &info);
    const DWORD error = GetLastError();
    CloseHandle(out);
    if (nothing != INVALID_HANDLE_VALUE) CloseHandle(nothing);
    if (!ok && feed) CloseHandle(feed);
    if (!ok) throw std::runtime_error("lancement impossible (erreur " + std::to_string(error) + ") : " + utf8(program));
    impl_->process = info.hProcess;
    impl_->job = CreateJobObjectW(nullptr, nullptr);
    AssignProcessToJobObject(impl_->job, info.hProcess);
    ResumeThread(info.hThread);
    CloseHandle(info.hThread);
    if (feed) { // un programme déjà fini ferme l'autre bout : l'écriture échoue alors sans attendre
        DWORD written = 0;
        WriteFile(feed, input.data(), DWORD(input.size()), &written, nullptr);
        CloseHandle(feed);
    }
}

Process::~Process() {
    if (!exit_code()) {
        TerminateJobObject(impl_->job, 1);
        WaitForSingleObject(impl_->process, 5000);
    }
    CloseHandle(impl_->process), CloseHandle(impl_->job);
}

std::optional<int> Process::exit_code() {
    DWORD code = 0;
    if (!impl_->code && WaitForSingleObject(impl_->process, 0) == WAIT_OBJECT_0 && GetExitCodeProcess(impl_->process, &code)) impl_->code = int(code);
    return impl_->code;
}
#else
struct Process::Impl {
    pid_t pid = 0;
    std::optional<int> code;
};

Process::Process(const fs::path& program, const std::vector<std::string>& args, const fs::path& directory, const fs::path& log, const std::string& input) : impl_(new Impl) {
    fs::create_directories(log.parent_path());
    std::vector<std::string> all{program.string()};
    all.insert(all.end(), args.begin(), args.end());
    std::vector<char*> argv;
    for (auto& a : all) argv.push_back(a.data());
    argv.push_back(nullptr);
    int feed[2] = {-1, -1};
    if (!input.empty() && socketpair(AF_UNIX, SOCK_STREAM, 0, feed) != 0) throw std::runtime_error("lancement impossible : " + utf8(program));
    impl_->pid = fork();
    if (impl_->pid < 0) {
        if (!input.empty()) close(feed[0]), close(feed[1]);
        throw std::runtime_error("lancement impossible : " + utf8(program));
    }
    if (impl_->pid == 0) {
        setpgid(0, 0);
        if (!input.empty() && (dup2(feed[0], 0) < 0 || close(feed[1]) != 0)) _exit(127);
        const int out = open(log.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (out < 0 || dup2(out, 1) < 0 || dup2(out, 2) < 0 || chdir(directory.c_str()) != 0) _exit(127);
        execv(argv[0], argv.data());
        _exit(127);
    }
    if (!input.empty()) {
        close(feed[0]);
        for (size_t at = 0; at < input.size();) {
            const ssize_t n = send(feed[1], input.data() + at, input.size() - at, MSG_NOSIGNAL);
            if (n <= 0) break;
            at += size_t(n);
        }
        close(feed[1]);
    }
}

Process::~Process() {
    if (exit_code()) return;
    kill(-impl_->pid, SIGKILL);
    waitpid(impl_->pid, nullptr, 0);
}

std::optional<int> Process::exit_code() {
    int status = 0;
    if (!impl_->code && waitpid(impl_->pid, &status, WNOHANG) == impl_->pid) impl_->code = WIFEXITED(status) ? WEXITSTATUS(status) : 1;
    return impl_->code;
}
#endif

} // namespace ozld
