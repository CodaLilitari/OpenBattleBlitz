#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>
#include <wincrypt.h>
#include <winhttp.h>
#else
#include <curl/curl.h>
#include <openssl/evp.h>
#include <openssl/x509.h>
#include <unistd.h>
#endif

#include "updater.hpp"
#include "update_key.hpp"
#include "version.hpp"
#include "../setup/setup.hpp"
#include "../third_party/stb_image.h"

#include <array>
#include <charconv>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace bb::updates {
namespace {
namespace fs=std::filesystem;
#ifdef _WIN32
constexpr char folder[]="OpenBattleBlitz-win64",filename[]="OpenBattleBlitz-win64.zip",executable[]="OpenBattleBlitz.exe";
#else
constexpr char folder[]="OpenBattleBlitz-linux-x64",filename[]="OpenBattleBlitz-linux-x64.tar.gz",executable[]="OpenBattleBlitz";
#endif
constexpr char latest[]="/CodaLilitari/OpenBattleBlitz/releases/latest/download/OpenBattleBlitz.updates";
constexpr size_t limit=64u<<20;
struct File { size_t length=0; std::string hash; };
struct Slice { size_t start=0, size=0; File file; };
struct Feed { std::string version; File file; size_t expanded=0; Slice program,recipe; };

void require(bool ok) {
    if (!ok) throw std::runtime_error("Invalid update");
}
std::string bytes(const fs::path& path,size_t bound) {
    require(fs::is_regular_file(fs::symlink_status(path)));
    auto length=fs::file_size(path);
    require(length<=bound);
    std::ifstream in(path,std::ios::binary);
    std::string out(size_t(length),'\0');
    require(out.size()<=bound && in.read(out.data(),out.size()) && in.peek()==EOF);
    return out;
}

std::string decode(std::string_view hex) {
    require(hex.size()%2==0);
    auto digit=[](char c) {
        if (c>='0' && c<='9') return c-'0';
        require(c>='a' && c<='f');
        return c-'a'+10;
    };
    std::string bin(hex.size()/2,0);
    for (size_t i=0;i<bin.size();++i) bin[i]=char((digit(hex[2*i])<<4)|digit(hex[2*i+1]));
    return bin;
}

#ifdef _WIN32
struct HashProvider {
    BCRYPT_ALG_HANDLE handle{};
    BCRYPT_HASH_HANDLE hash{};
    ~HashProvider() {
        if (hash) BCryptDestroyHash(hash);
        if (handle) BCryptCloseAlgorithmProvider(handle,0);
    }
};
struct PublicKey {
    CERT_PUBLIC_KEY_INFO* info{};
    BCRYPT_KEY_HANDLE handle{};
    ~PublicKey() { if (handle) BCryptDestroyKey(handle); if (info) LocalFree(info); }
};
std::string digest(std::string_view data) {
    HashProvider sha;
    std::string out(32,0);
    require(BCryptOpenAlgorithmProvider(&sha.handle,BCRYPT_SHA256_ALGORITHM,nullptr,0)==0);
    require(BCryptCreateHash(sha.handle,&sha.hash,nullptr,0,nullptr,0,0)==0);
    require(BCryptHashData(sha.hash,(PUCHAR)data.data(),ULONG(data.size()),0)==0);
    require(BCryptFinishHash(sha.hash,(PUCHAR)out.data(),32,0)==0);
    return out;
}
void authentic(std::string_view data,const std::string& signature,const std::string& der) {
    PublicKey key;
    DWORD n=0;
    require(CryptDecodeObjectEx(X509_ASN_ENCODING,X509_PUBLIC_KEY_INFO,(const BYTE*)der.data(),
                               DWORD(der.size()),CRYPT_DECODE_ALLOC_FLAG,nullptr,&key.info,&n));
    require(CryptImportPublicKeyInfoEx2(X509_ASN_ENCODING,key.info,0,nullptr,&key.handle));
    auto hash=digest(data);
    BCRYPT_PKCS1_PADDING_INFO pad{BCRYPT_SHA256_ALGORITHM};
    require(BCryptVerifySignature(key.handle,&pad,(PUCHAR)hash.data(),ULONG(hash.size()),
            (PUCHAR)signature.data(),ULONG(signature.size()),BCRYPT_PAD_PKCS1)==0);
}
#else
std::string digest(std::string_view data) {
    std::string out(32,0);
    unsigned int length=0;
    require(EVP_Digest(data.data(),data.size(),(unsigned char*)out.data(),&length,EVP_sha256(),nullptr)==1 && length==32);
    return out;
}
void authentic(std::string_view data,const std::string& signature,const std::string& der) {
    auto p=(const unsigned char*)der.data();
    std::unique_ptr<EVP_PKEY,decltype(&EVP_PKEY_free)> key(d2i_PUBKEY(nullptr,&p,long(der.size())),EVP_PKEY_free);
    std::unique_ptr<EVP_MD_CTX,decltype(&EVP_MD_CTX_free)> ctx(EVP_MD_CTX_new(),EVP_MD_CTX_free);
    require(key && ctx && EVP_PKEY_id(key.get())==EVP_PKEY_RSA &&
            EVP_DigestVerifyInit(ctx.get(),nullptr,EVP_sha256(),nullptr,key.get())==1 &&
            EVP_DigestVerify(ctx.get(),(const unsigned char*)signature.data(),signature.size(),
                             (const unsigned char*)data.data(),data.size())==1);
}
#endif

// Accept just three bounded decimal components. No suffix, path, scheme or
// executable name ever comes from a server-provided string.
int versionCode(const std::string& version) {
    int code=0;
    const char *s=version.data(),*end=s+version.size();
    for (int i=0;i<3;++i) {
        int n=0;
        require(s<end && *s>='0' && *s<='9');
        auto [p,ec]=std::from_chars(s,end,n);
        require(ec==std::errc() && n<=999 && (*s!='0' || p==s+1));
        code=code*1000+n;
        if (i<2) { require(p<end && *p=='.'); s=p+1; }
        else require(p==end);
    }
    return code;
}
bool newer(const std::string& a,const std::string& b) { return versionCode(a)>versionCode(b); }

Feed verify(const std::string& raw,const std::string& key) {
    constexpr size_t signatureLine=10+768+1;
    require(raw.size()>signatureLine && raw.size()<=4096 && raw.back()=='\n');
    size_t end=raw.size()-signatureLine;
    require(raw[end-1]=='\n' && raw.compare(end,10,"signature ")==0);
    authentic(std::string_view(raw).substr(0,end),decode(std::string_view(raw).substr(end+10,768)),key);
    std::istringstream in(raw.substr(0,end));
    in.imbue(std::locale::classic());
    auto expect=[&](const char* text) { std::string s; require((in>>s) && s==text); };
    auto number=[&](bool zero=false) {
        size_t n=0;
        require((in>>n) && n<=limit && (zero || n>0));
        return n;
    };
    auto file=[&]() {
        size_t n=number();
        std::string hash;
        require((in>>hash) && hash.size()==64);
        return File{n,decode(hash)};
    };
    auto part=[&](size_t size,bool tar) {
        Slice slice{number(),number(),file()};
        require(slice.start<=size && slice.size<=size-slice.start && (!tar || slice.file.length==slice.size));
        return slice;
    };
    Feed target;
    expect("OBB-UPDATE-1"); expect("version");
    in>>target.version; versionCode(target.version);
    for (bool tar:{false,true}) {
        expect(tar?"linux-x64":"win64");
        auto package=file();
        auto expanded=number(true);
        require(tar?(expanded>0 && package.length>18):(expanded==0));
        auto program=part(tar?expanded:package.length,tar);
        auto recipe=part(tar?expanded:package.length,tar);
#ifdef _WIN32
        bool mine=!tar;
#else
        bool mine=tar;
#endif
        if (mine) {
            target.file=package; target.expanded=expanded;
            target.program=program; target.recipe=recipe;
        }
    }
    expect("android"); file();
    std::string extra;
    require(!(in>>extra));
    return target;
}

bool approved(const std::string& version,bool automatic,const std::string& requested) {
    return automatic || (!requested.empty() && requested==version);
}

bool matches(std::string_view data,const File& file) {
    return data.size()==file.length && digest(data)==file.hash;
}
std::string inflate(std::string_view in,size_t size) {
    require(in.size()<=limit && size<=limit);
    std::string out(size,0);
    require(stbi_zlib_decode_noheader_buffer(out.data(),int(size),in.data(),int(in.size()))==int(size));
    return out;
}
void save(const fs::path& file,std::string_view data) {
    std::ofstream out(file,std::ios::binary);
    out.write(data.data(),data.size());
    out.close();
    require(bool(out));
}

bool directory(const fs::path& path) {
    if (!fs::is_directory(fs::symlink_status(path))) return false;
#ifdef _WIN32
    if (GetFileAttributesW(path.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT) return false;
#endif
    return true;
}
Feed healthy(const fs::path& path,const std::string& key) {
    require(directory(path) && directory(path/"recipes"));
    auto feed=verify(bytes(path/"OpenBattleBlitz.updates",4096),key);
    require(matches(bytes(path/executable,feed.program.file.length),feed.program.file) &&
            matches(bytes(path/"recipes/hd-v1.obr",feed.recipe.file.length),feed.recipe.file));
    return feed;
}

fs::path candidate(const fs::path& root,const std::string& key,const std::string& current) {
    fs::path best;
    auto version=current;
    auto cache=root/"updates";
    if (!directory(cache)) return {};
    for (const auto& entry:fs::directory_iterator(cache)) {
        try {
            auto name=entry.path().filename().string();
            if (!newer(name,version) || healthy(entry.path(),key).version!=name) continue;
            best=entry.path()/executable;
            version=name;
        } catch (const std::exception&) { /* An unusable slot cannot stop the local player. */ }
    }
    return best;
}

bool stage(const fs::path& root,const Feed& feed,const std::string& payload,
           const std::string& raw,const std::string& key) {
    // No archive path is opened or unpacked. Both ranges, the archive and
    // each of the resulting files are covered by the signed manifest.
    if (!matches(payload,feed.file)) return false;
    const auto cache=root/"updates";
    fs::create_directories(cache);
    require(directory(cache));
    const auto final=cache/feed.version;
    if (fs::exists(final)) return false;
    const auto temp=cache/("incoming-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    require(fs::create_directory(temp));
    try {
        require(fs::create_directory(temp/"recipes"));
        std::string expanded;
        if (feed.expanded) expanded=inflate(std::string_view(payload).substr(10,payload.size()-18),feed.expanded);
        auto extract=[&](const Slice& s,const fs::path& path) {
            std::string_view chunk=std::string_view(feed.expanded?expanded:payload).substr(s.start,s.size);
            std::string unzipped;
            if (!feed.expanded) { unzipped=inflate(chunk,s.file.length); chunk=unzipped; }
            require(matches(chunk,s.file));
            save(temp/path,chunk);
        };
        extract(feed.program,executable);
        extract(feed.recipe,"recipes/hd-v1.obr");
        save(temp/"OpenBattleBlitz.updates",raw);
        require(healthy(temp,key).version==feed.version);
#ifndef _WIN32
        fs::permissions(temp/executable,fs::perms::owner_exec,fs::perm_options::add);
#endif
        fs::rename(temp,final);
        return true;
    } catch (const std::exception&) {
        std::error_code ec;
        fs::remove_all(temp,ec);
        throw;
    }
}

std::string assetUrl(const Feed& feed) {
    return "/CodaLilitari/OpenBattleBlitz/releases/download/v"+feed.version+"/"+filename;
}

#ifdef _WIN32
struct Internet {
    HINTERNET handle;
    explicit Internet(HINTERNET value):handle(value) { require(handle!=nullptr); }
    ~Internet() { WinHttpCloseHandle(handle); }
};
std::string download(std::string path,size_t maximum,std::stop_token stop) {
    Internet session(WinHttpOpen(L"OpenBattleBlitz update",WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                WINHTTP_NO_PROXY_NAME,WINHTTP_NO_PROXY_BYPASS,0));
    require(WinHttpSetTimeouts(session.handle,4000,5000,5000,7500));
    Internet connection(WinHttpConnect(session.handle,L"github.com",INTERNET_DEFAULT_HTTPS_PORT,0));
    std::wstring uri(path.begin(),path.end());
    Internet request(WinHttpOpenRequest(connection.handle,L"GET",uri.c_str(),nullptr,
                                        WINHTTP_NO_REFERER,WINHTTP_DEFAULT_ACCEPT_TYPES,WINHTTP_FLAG_SECURE));
    DWORD policy=WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP;
    require(WinHttpSetOption(request.handle,WINHTTP_OPTION_REDIRECT_POLICY,&policy,sizeof(policy)));
    DWORD disabled=WINHTTP_DISABLE_COOKIES|WINHTTP_DISABLE_AUTHENTICATION;
    require(WinHttpSetOption(request.handle,WINHTTP_OPTION_DISABLE_FEATURE,&disabled,sizeof(disabled)));
    require(WinHttpSendRequest(request.handle,WINHTTP_NO_ADDITIONAL_HEADERS,0,WINHTTP_NO_REQUEST_DATA,0,0,0));
    require(WinHttpReceiveResponse(request.handle,nullptr));
    DWORD status=0,len=sizeof(status);
    require(WinHttpQueryHeaders(request.handle,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,
                                WINHTTP_HEADER_NAME_BY_INDEX,&status,&len,WINHTTP_NO_HEADER_INDEX) && status==200);
    std::string data;
    auto end=std::chrono::steady_clock::now()+std::chrono::seconds(75);
    for (;;) {
        require(!stop.stop_requested() && std::chrono::steady_clock::now()<end);
        char buf[32768];
        DWORD n=0;
        require(WinHttpReadData(request.handle,buf,sizeof(buf),&n) && n<=maximum-data.size());
        if (!n) return data;
        data.append(buf,n);
    }
}
#else
struct Response {
    std::string data;
    size_t limit;
    std::stop_token stop;
};
size_t append(char* data,size_t width,size_t count,void* arg) noexcept {
    auto& dst=*static_cast<Response*>(arg);
    if (!width || dst.stop.stop_requested() || count>(dst.limit-dst.data.size())/width) return 0;
    try { dst.data.append(data,width*count); }
    catch (...) { return 0; }
    return width*count;
}
int cancel(void* arg,curl_off_t,curl_off_t,curl_off_t,curl_off_t) {
    return static_cast<Response*>(arg)->stop.stop_requested();
}
std::string download(std::string path,size_t maximum,std::stop_token stop) {
    static const auto init=curl_global_init(CURL_GLOBAL_DEFAULT);
    require(init==CURLE_OK);
    std::unique_ptr<CURL,decltype(&curl_easy_cleanup)> session(curl_easy_init(),curl_easy_cleanup);
    CURL* curl=session.get();
    require(curl!=nullptr);
    Response response{{},maximum,stop};
    auto set=[&](CURLoption option,auto value){require(curl_easy_setopt(curl,option,value)==CURLE_OK);};
    auto url="https://github.com"+path;
    set(CURLOPT_URL,url.c_str()); set(CURLOPT_USERAGENT,"OpenBattleBlitz update");
    set(CURLOPT_NOSIGNAL,1L); set(CURLOPT_FAILONERROR,1L);
    set(CURLOPT_CONNECTTIMEOUT,7L); set(CURLOPT_TIMEOUT,75L);
    set(CURLOPT_FOLLOWLOCATION,1L); set(CURLOPT_MAXREDIRS,5L);
#if LIBCURL_VERSION_NUM >= 0x075500
    set(CURLOPT_PROTOCOLS_STR,"https"); set(CURLOPT_REDIR_PROTOCOLS_STR,"https");
#else
    set(CURLOPT_PROTOCOLS,long(CURLPROTO_HTTPS)); set(CURLOPT_REDIR_PROTOCOLS,long(CURLPROTO_HTTPS));
#endif
    set(CURLOPT_WRITEFUNCTION,append); set(CURLOPT_WRITEDATA,&response);
    set(CURLOPT_XFERINFOFUNCTION,cancel); set(CURLOPT_XFERINFODATA,&response); set(CURLOPT_NOPROGRESS,0L);
    long code=0;
    require(curl_easy_perform(curl)==CURLE_OK &&
            curl_easy_getinfo(curl,CURLINFO_RESPONSE_CODE,&code)==CURLE_OK && code==200);
    return std::move(response.data);
}
#endif

bool ordinaryPlayer() {
    std::error_code ec;
    return fs::equivalent(setup::executableDirectory()/executable,
#ifdef _WIN32
        [] {
            std::wstring path(32768,0);
            auto n=GetModuleFileNameW(nullptr,path.data(),DWORD(path.size()));
            path.resize(n);
            return fs::path(path);
        }(),
#else
        "/proc/self/exe",
#endif
        ec);
}
} // namespace

bool handoff([[maybe_unused]] char** argv) {
    try {
        if (!ordinaryPlayer()) return false;
        auto path=candidate(setup::home(),decode(publicKey),playerVersion);
        if (path.empty()) return false;
#ifdef _WIN32
        std::wstring args=GetCommandLineW();
        STARTUPINFOW info{};
        info.cb=sizeof(info);
        PROCESS_INFORMATION child{};
        if (!CreateProcessW(path.c_str(),args.data(),nullptr,nullptr,FALSE,0,nullptr,nullptr,&info,&child)) return false;
        CloseHandle(child.hThread);
        CloseHandle(child.hProcess);
        return true;
#else
        if (argv) execv(path.c_str(),argv);
#endif
    } catch (const std::exception&) {}
    return false;
}
void Client::start(PlayerUi& ui,bool allow) {
    try { ui.allowUpdates=allow && !ui.root.empty() && ordinaryPlayer(); }
    catch (const std::exception&) { ui.allowUpdates=false; }
    if (!ui.allowUpdates) { ui.updateText="Disabled"; return; }
    if (ui.prefs.automatic) request(ui);
}
void Client::request(PlayerUi& ui) {
    if (!ui.allowUpdates || status_==Status::Checking || status_==Status::Ready) return;
    auto requested=status_==Status::Available?available_:std::string{};
    status_=Status::Checking;
    ui.updateText="Checking...";
    try {
        thread_=std::jthread([this,root=ui.root,automatic=ui.prefs.automatic,requested](std::stop_token stop) {
            try {
                auto key=decode(publicKey);
                auto raw=download(latest,4096,stop);
                auto feed=verify(raw,key);
                if (!newer(feed.version,playerVersion)) { status_=Status::Current; return; }
                if (!candidate(root,key,playerVersion).empty()) { status_=Status::Ready; return; }
                if (!approved(feed.version,automatic,requested)) {
                    available_=feed.version;
                    status_=Status::Available;
                    return;
                }
                auto payload=download(assetUrl(feed),feed.file.length,stop);
                if (stop.stop_requested() || !stage(root,feed,payload,raw,key)) throw std::runtime_error("Not staged");
                status_=Status::Ready;
            } catch (const std::exception&) { status_=Status::Failed; }
        });
    } catch (const std::exception&) { status_=Status::Failed; }
}
void Client::poll(PlayerUi& ui) {
    if (!ui.allowUpdates) return;
    switch (status_.load()) {
        case Status::Available: ui.updateText="Get "+available_; break;
        case Status::Ready: ui.updateText="Restart to apply"; break;
        case Status::Current: ui.updateText="Up to date"; break;
        case Status::Failed: ui.updateText="Check failed"; break;
        case Status::Checking: ui.updateText="Checking..."; break;
        default: break;
    }
}
void Client::change(PlayerUi& ui,DirectorEngine& engine,PlayerUi::Action option) {
    if (option==PlayerUi::Action::Update) request(ui);
    else if (option==PlayerUi::Action::Automatic) {
        const bool wasEnabled=ui.prefs.automatic;
        if (!ui.allowUpdates && !wasEnabled) return;
        ui.apply(engine,option);
        if (ui.prefs.automatic==wasEnabled) return;
        if (ui.prefs.automatic && ui.allowUpdates) request(ui);
        else if (thread_.joinable()) thread_.request_stop();
    } else ui.apply(engine,option);
}
} // namespace bb::updates
