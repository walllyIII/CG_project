#include "app/recorder.hpp"
#include "engine/log.hpp"
#include <windows.h>
#include <filesystem>
#include <algorithm>
#include <cstdlib>
#include <vector>

namespace {
struct Handle {
    HANDLE value=nullptr;
    Handle()=default;
    Handle(const Handle&)=delete;
    Handle& operator=(const Handle&)=delete;
    ~Handle(){ close(); }
    void close(){
        if(value && value!=INVALID_HANDLE_VALUE) CloseHandle(value);
        value=nullptr;
    }
};

struct Inheritance {
    // Only the pipe and the diagnostics handle may be inherited.
    std::vector<unsigned char> storage;
    LPPROC_THREAD_ATTRIBUTE_LIST attributes=nullptr;
    bool init(HANDLE* list,size_t count) {
        SIZE_T bytes=0;
        InitializeProcThreadAttributeList(nullptr,1,0,&bytes);
        if(!bytes)return false;
        storage.resize(bytes);
        auto p=reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
        if(!InitializeProcThreadAttributeList(p,1,0,&bytes))return false;
        attributes=p;
        return UpdateProcThreadAttribute(p,0,PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                         list,sizeof(HANDLE)*count,nullptr,nullptr)!=FALSE;
    }
    ~Inheritance(){if(attributes)DeleteProcThreadAttributeList(attributes);}
};

std::wstring encoder() {
    // Do not include the recording directory in the search. The shell
    // never sees a command, path or byte of image data.
    const wchar_t* path=_wgetenv(L"PATH");
    if(!path || !*path)return {};
    std::vector<wchar_t> buf(32768);
    auto n=SearchPathW(path,L"ffmpeg.exe",nullptr,DWORD(buf.size()),buf.data(),nullptr);
    if(!n || n>=buf.size())return {};
    return std::wstring(buf.data(),n);
}
} // namespace

struct VideoRecorder::State {
    std::filesystem::path temporary,output;
    Handle pipe,process;
    size_t bytes=0;
    int frames=0;
    bool failed=false,started=false;
    DWORD stop(){
        pipe.close();
        if(!process.value)return 1;
        DWORD code=1;
        if(WaitForSingleObject(process.value,INFINITE)==WAIT_OBJECT_0)
            GetExitCodeProcess(process.value,&code);
        process.close();
        return code;
    }
    ~State() {
        stop();
        if(started)DeleteFileW(temporary.c_str());
    }
};

VideoRecorder::VideoRecorder():m(std::make_unique<State>()) {}
VideoRecorder::~VideoRecorder()=default;

bool VideoRecorder::open(const std::string& folder,int width,int height,int fps) {
    if(m->started || width<=0 || height<=0 || (width&1) || (height&1) || fps<=0) {
        logger::error("record: video needs an even pixel width and height and a positive frame rate");
        return false;
    }
    const auto exe=encoder();
    if(exe.empty()) {
        logger::error("record: ffmpeg.exe missing from PATH. Use --record without --video-only to keep PNG files.");
        return false;
    }
    const auto dir=std::filesystem::absolute(std::filesystem::u8path(folder));
    std::wstring file=L"take_"+std::to_wstring(GetCurrentProcessId())+L"_"+
                      std::to_wstring(GetTickCount64())+L".tmp.mp4";
    m->output=dir/"titanic_teaser.mp4";
    m->temporary=dir/file;
    m->bytes=size_t(width)*height*4;
    SECURITY_ATTRIBUTES sa{sizeof(SECURITY_ATTRIBUTES),nullptr,TRUE};
    Handle read,diagnostics;
    if(!CreatePipe(&read.value,&m->pipe.value,&sa,1u<<20) ||
       !SetHandleInformation(m->pipe.value,HANDLE_FLAG_INHERIT,0))return false;
    const auto err=GetStdHandle(STD_ERROR_HANDLE);
    if(!err || err==INVALID_HANDLE_VALUE ||
       !DuplicateHandle(GetCurrentProcess(),err,GetCurrentProcess(),&diagnostics.value,
                        0,TRUE,DUPLICATE_SAME_ACCESS)) {
        diagnostics.value=CreateFileW(L"NUL",GENERIC_WRITE,FILE_SHARE_WRITE|FILE_SHARE_READ,
                                       &sa,OPEN_EXISTING,0,nullptr);
        if(diagnostics.value==INVALID_HANDLE_VALUE)return false;
    }
    Inheritance inherit;
    HANDLE allowed[]={read.value,diagnostics.value};
    if(!inherit.init(allowed,2))return false;
    STARTUPINFOEXW info{};
    info.StartupInfo.cb=sizeof(info);
    info.StartupInfo.dwFlags=STARTF_USESTDHANDLES;
    info.StartupInfo.hStdInput=read.value;
    info.StartupInfo.hStdOutput=info.StartupInfo.hStdError=diagnostics.value;
    info.lpAttributeList=inherit.attributes;
    std::wstring args=L"ffmpeg.exe -nostdin -n -hide_banner -loglevel error -f rawvideo -pix_fmt rgba -s "+
        std::to_wstring(width)+L"x"+std::to_wstring(height)+L" -framerate "+std::to_wstring(fps)+
        L" -i pipe:0 -map 0:v:0 -an -vf scale=out_color_matrix=bt709:out_range=tv,format=yuv420p"
        L" -colorspace bt709 -color_trc bt709 -color_primaries bt709 -c:v libx264 -threads 6"
        L" -preset medium -crf 15 -g "+std::to_wstring(fps*2)+L" -movflags +faststart "+file;
    PROCESS_INFORMATION process{};
    if(GetFileAttributesW(m->temporary.c_str())!=INVALID_FILE_ATTRIBUTES ||
       !CreateProcessW(exe.c_str(),args.data(),nullptr,nullptr,TRUE,
                       CREATE_NO_WINDOW|EXTENDED_STARTUPINFO_PRESENT,nullptr,dir.c_str(),
                       &info.StartupInfo,&process)) {
        logger::error("record: cannot start FFmpeg (Windows error %lu)",GetLastError());
        return false;
    }
    CloseHandle(process.hThread);
    m->process.value=process.hProcess;
    m->started=true;
    return true;
}

bool VideoRecorder::append(const std::vector<uint8_t>& rgba) {
    if(m->failed || !m->pipe.value || m->bytes!=rgba.size()) {
        m->failed=true;
        return false;
    }
    size_t offset=0;
    while(offset<rgba.size()) {
        DWORD done=0;
        DWORD size=DWORD(std::min<size_t>(rgba.size()-offset,1u<<20));
        if(!WriteFile(m->pipe.value,rgba.data()+offset,size,&done,nullptr) || !done) {
            logger::error("record: pipe closed at frame %d (Windows error %lu)",m->frames,GetLastError());
            m->failed=true;
            return false;
        }
        offset+=done;
    }
    ++m->frames;
    return true;
}
bool VideoRecorder::finish() {
    const DWORD code=m->stop();
    if(code || !m->started || m->failed || m->frames<1) {
        logger::error("record: incomplete take, %d frames, encoder exit %lu",m->frames,code);
        return false;
    }
    // The previous take survives a missing encoder, failed frame or disk error.
    if(!MoveFileExW(m->temporary.c_str(),m->output.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)) {
        logger::error("record: could not install the MP4 (Windows error %lu)",GetLastError());
        return false;
    }
    m->started=false;
    logger::info("record OK: %d frames -> titanic_teaser.mp4",m->frames);
    return true;
}
