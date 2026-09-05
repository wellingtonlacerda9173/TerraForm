#include "user_paths.h"

#include <windows.h>

#include <cstdarg>
#include <cstdio>
#include <ctime>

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

const std::string& user_data_dir() {
    static std::string cached;
    static bool done = false;
    if (done) return cached;
    done = true;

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
    DWORD flags = MOVEFILE_COPY_ALLOWED;
    if (replace_existing) flags |= MOVEFILE_REPLACE_EXISTING;
    return MoveFileExA(from.c_str(), to.c_str(), flags) != 0;
}

unsigned long last_os_error() {
    return (unsigned long)GetLastError();
}
