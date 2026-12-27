#include "../src/platform/updater.cpp"
#include <iostream>

using namespace bb::updates;
namespace fs=std::filesystem;

int main(int argc,char** argv) {
    int count=0;
    auto check=[&](bool ok) { ++count; if (!ok) throw std::runtime_error("update check "+std::to_string(count)); };
    try {
        if (argc!=2 && argc!=3) throw std::runtime_error("Provide a test fixture directory");
        const fs::path base=argv[1];
        const bool real=argc==3 && std::string_view(argv[2])=="--release";
        const bool online=argc==3 && std::string_view(argv[2])=="--online";
        const bool production=real || online;
        const auto key=production?decode(publicKey):bytes(base/"key.der",1024);
        const auto raw=online?download(latest,4096,{}):bytes(base/(real?"OpenBattleBlitz.updates":"good"),4096);
        auto feed=verify(raw,key);
        if (!production) {
            check(feed.version=="2.10.1");
            // Offline rollback must let a player opt out before a normal launch.
            bb::GameData game;
            bb::DirectorEngine engine(&game);
            bb::PlayerUi ui;
            Client client;
            ui.prefs.automatic=true;
            client.start(ui,false);
            check(!ui.allowUpdates);
            client.change(ui,engine,bb::PlayerUi::Action::Automatic);
            check(!ui.prefs.automatic);
            client.change(ui,engine,bb::PlayerUi::Action::Automatic);
            check(!ui.prefs.automatic && !ui.allowUpdates);
            check(!approved(feed.version,false,""));
            check(!approved(feed.version,false,"2.9.5"));
            check(approved(feed.version,false,"2.10.1"));
            check(approved(feed.version,true,""));
            check(newer(feed.version,"2.9.99") && !newer("2.10.1",feed.version));
            check(!newer(verify(bytes(base/"old",4096),key).version,bb::playerVersion));
            auto rejects=[&](auto tryIt) {
                bool refused=false;
                try { tryIt(); } catch (const std::exception&) { refused=true; }
                check(refused);
            };
            for (auto bad:{"bad","huge","invalid","extra"}) rejects([&]{verify(bytes(base/bad,4096),key);});
            rejects([&]{verify(raw,decode(publicKey));});
            rejects([&]{verify(raw.substr(1),key);});
            rejects([&]{verify(raw+"x",key);});
        } else check(feed.version==bb::playerVersion);

        auto package=online?download(assetUrl(feed),feed.file.length,{}):bytes(base/filename,limit);
        auto bad=package;
        bad[0]^=1;
        auto root=base/(std::string(online?"online-check-":"update-check-")+folder);
        if (fs::exists(root)) throw std::runtime_error("Run in a fresh fixture directory");
        check(fs::create_directory(root));
        check(!stage(root,feed,bad,raw,key));
        check(candidate(root,key,"0.0.1").empty());
        check(stage(root,feed,package,raw,key));
        auto selected=candidate(root,key,"0.0.1");
        check(!selected.empty());
        check(candidate(root,key,feed.version).empty());
        check(!fs::exists(selected.parent_path()/"ignored"));
        check(!fs::exists(selected.parent_path()/"bb_headless.exe"));
        check(!fs::exists(selected.parent_path()/"bb_headless"));
        check(healthy(selected.parent_path(),key).version==feed.version);
        if (!production) {
            check(candidate(root,decode(publicKey),"0.0.1").empty());
            check(bytes(selected,limit)==bytes(base/folder/executable,limit));
            check(bytes(selected.parent_path()/"recipes/hd-v1.obr",limit)==bytes(base/folder/"recipes/hd-v1.obr",limit));
            std::ofstream(selected,std::ios::app|std::ios::binary)<<"changed";
            check(candidate(root,key,"0.0.1").empty());
            check(!stage(root,feed,package,raw,key)); // no replacing an existing directory
            check(candidate(root,key,"0.0.1").empty());
        }
        std::cout<<"Verified "<<feed.version<<" for "<<folder<<", "<<count<<" update checks passed\n";
        return 0;
    } catch(const std::exception& e) {
        std::cerr<<"Update test failed at "<<count<<": "<<e.what()<<'\n'; return 1;
    }
}
