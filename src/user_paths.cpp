#include "user_paths.h"

#include <windows.h>

#include <io.h>

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>

namespace {

// Garante que o diretorio existe. Cria so' o ultimo nivel: os pais aqui sao sempre %APPDATA%
// (que o Windows garante) ou user_data_dir() (criado logo antes), entao nao ha necessidade de
// criacao recursiva.
bool ensure_dir(const std::string& path_with_slash) {
    if (path_with_slash.empty()) return false;
    std::string dir = path_with_slash;
    if (dir.back() == '\\' || dir.back() == '/') dir.pop_back();
    if (dir.empty()) return false;
    if (CreateDirectoryA(dir.c_str(), nullptr)) return true;
    return GetLastError() == ERROR_ALREADY_EXISTS;
}

std::string g_custom_data_dir;       // com barra final; vazio = %APPDATA%\TerraForm
bool g_data_dir_in_use = false;      // user_data_dir() ja entregou um caminho a alguem

std::string env_var(const char* name) {
    char buf[MAX_PATH * 2];
    DWORD n = GetEnvironmentVariableA(name, buf, (DWORD)sizeof(buf));
    if (n == 0 || n >= sizeof(buf)) return std::string();
    return std::string(buf, n);
}

}  // namespace

const std::string& exe_dir() {
    static std::string cached;
    static bool done = false;
    if (done) return cached;
    done = true;

    char buf[MAX_PATH * 2];
    DWORD n = GetModuleFileNameA(nullptr, buf, (DWORD)sizeof(buf));
    if (n == 0 || n >= sizeof(buf)) {
        // Nao ha para onde recorrer: devolve vazio, o que faz os candidatos virarem os relativos
        // antigos - degradacao para o comportamento anterior, nao um caminho invalido.
        cached.clear();
        return cached;
    }
    std::string full(buf, n);
    size_t slash = full.find_last_of("\\/");
    cached = (slash == std::string::npos) ? std::string() : full.substr(0, slash + 1);
    return cached;
}

bool set_user_data_dir(const std::string& dir) {
    if (g_data_dir_in_use || dir.empty()) return false;
    std::error_code ec;
    std::filesystem::path full = std::filesystem::absolute(dir, ec);
    if (ec) return false;
    std::filesystem::create_directories(full, ec);
    if (!std::filesystem::is_directory(full, ec)) return false;

    std::string text = full.make_preferred().string();
    if (text.back() != '\\') text += '\\';
    g_custom_data_dir = text;
    return true;
}

bool user_data_dir_is_custom() { return !g_custom_data_dir.empty(); }

const std::string& user_data_dir() {
    static std::string cached;
    static bool done = false;
    if (done) return cached;
    done = true;
    g_data_dir_in_use = true;

    if (user_data_dir_is_custom()) {
        cached = g_custom_data_dir;
        return cached;
    }

    std::string base = env_var("APPDATA");
    if (base.empty()) {
        std::string profile = env_var("USERPROFILE");
        if (!profile.empty()) base = profile + "\\AppData\\Roaming";
    }

    if (!base.empty()) {
        if (base.back() != '\\' && base.back() != '/') base += '\\';
        std::string candidate = base + "TerraForm\\";
        if (ensure_dir(candidate)) {
            cached = candidate;
            return cached;
        }
    }

    // Ultimo recurso: ao lado do exe. Perde o isolamento por usuario e falha se a instalacao for
    // somente-leitura, mas e' melhor que devolver um caminho que nao existe.
    cached = exe_dir();
    return cached;
}

const std::string& saves_dir() {
    static std::string cached;
    static bool done = false;
    if (done) return cached;
    done = true;

    std::string candidate = user_data_dir() + "saves\\";
    cached = ensure_dir(candidate) ? candidate : user_data_dir();
    return cached;
}

std::string user_data_path(const char* filename) {
    return user_data_dir() + filename;
}

void log_line(const char* fmt, ...) {
    std::string path = user_data_path("log.txt");
    FILE* f = std::fopen(path.c_str(), "a");
    if (!f) return;

    std::time_t now = std::time(nullptr);
    std::tm tm_buf{};
    if (localtime_s(&tm_buf, &now) == 0) {
        char stamp[32];
        std::strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", &tm_buf);
        std::fprintf(f, "[%s] ", stamp);
    }

    va_list args;
    va_start(args, fmt);
    std::vfprintf(f, fmt, args);
    va_end(args);

    std::fputc('\n', f);
    std::fclose(f);
}

bool move_file_replace(const std::string& from, const std::string& to, bool replace_existing) {
    DWORD flags = MOVEFILE_COPY_ALLOWED | MOVEFILE_WRITE_THROUGH;
    if (replace_existing) flags |= MOVEFILE_REPLACE_EXISTING;
    return MoveFileExA(from.c_str(), to.c_str(), flags) != 0;
}

bool write_file_durable(const std::string& path, const std::string& bytes) {
    const HANDLE file = CreateFileA(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    LARGE_INTEGER size{};
    const bool ok = WriteFile(file, bytes.data(), (DWORD)bytes.size(), &written, nullptr) && written == bytes.size() &&
                    FlushFileBuffers(file) && GetFileSizeEx(file, &size) && size.QuadPart == (LONGLONG)bytes.size();
    return CloseHandle(file) && ok;
}

unsigned long last_os_error() {
    return (unsigned long)GetLastError();
}

void attach_parent_console() {
    if (_fileno(stdout) >= 0 && _get_osfhandle(_fileno(stdout)) != -2) return;
    if (!AttachConsole(ATTACH_PARENT_PROCESS)) return;
    std::freopen("CONOUT$", "w", stdout);
    std::freopen("CONOUT$", "w", stderr);
}

void silence_crash_dialogs() {
    SetErrorMode(SetErrorMode(0) | SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
    _set_error_mode(_OUT_TO_STDERR);
}
