#include "WorldStore.h"
#include "WorldSerializer.h"
#include <fstream>
#include <stdexcept>
#ifdef _WIN32
#define NOMINMAX
#include <Windows.h>
#endif

namespace world {
ReadResult WorldStore::Read(const std::filesystem::path& path) {
    try {
        const auto size=std::filesystem::file_size(path);
        if(size>MaxFileBytes) return {std::nullopt,"World file exceeds 16 MiB limit"};
        std::ifstream file(path,std::ios::binary);
        if(!file) return {std::nullopt,"Cannot open world file: " + path.string()};
        std::string text(static_cast<size_t>(size),'\0');
        file.read(text.data(),static_cast<std::streamsize>(size));
        if(!file || file.peek()!=std::char_traits<char>::eof())
            return {std::nullopt,"World file changed or could not be fully read"};
        return WorldSerializer::Decode(text);
    } catch(const std::exception& e) { return {std::nullopt,e.what()}; }
}
Result WorldStore::Write(const std::filesystem::path& path, const WorldSnapshot& snapshot) {
    auto temporary=path; temporary += ".tmp";
    auto backup=path; backup += ".bak";
    bool createdTemporary=false;
    try {
        const auto text=WorldSerializer::Encode(snapshot);
        if(text.size()>MaxFileBytes) throw std::runtime_error("World exceeds 16 MiB limit");
        if(path.empty() || path.filename().empty()) throw std::runtime_error("Choose a world filename");
        if(path.has_parent_path()) std::filesystem::create_directories(path.parent_path());
        std::ofstream file(temporary,std::ios::binary|std::ios::trunc);
        if(!file) throw std::runtime_error("Cannot create temporary world file");
        createdTemporary=true;
        file.write(text.data(),static_cast<std::streamsize>(text.size()));
        file.flush(); file.close();
        if(!file) throw std::runtime_error("Could not finish writing world file");
#ifdef _WIN32
        const auto handle=CreateFileW(temporary.c_str(),GENERIC_WRITE,0,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(handle==INVALID_HANDLE_VALUE) throw std::runtime_error("Cannot flush temporary world file");
        const bool flushed=FlushFileBuffers(handle)!=0; CloseHandle(handle);
        if(!flushed) throw std::runtime_error("Could not flush world file to disk");
#endif
        if(std::filesystem::exists(path))
            std::filesystem::copy_file(path,backup,std::filesystem::copy_options::overwrite_existing);
#ifdef _WIN32
        if(!MoveFileExW(temporary.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))
            throw std::runtime_error("Cannot replace world file (Windows error " + std::to_string(GetLastError()) + ")");
#else
        std::filesystem::rename(temporary,path);
#endif
        return {true,{}};
    } catch(const std::exception& e) {
        if(createdTemporary) { std::error_code ignored; std::filesystem::remove(temporary,ignored); }
        return {false,e.what()};
    }
}
}
