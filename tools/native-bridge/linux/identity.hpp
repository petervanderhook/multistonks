#pragma once
#include "../transport/worker/session-worker.hpp"
#include "../src/native-client-permit.hpp"
#include <arpa/inet.h>
#include <algorithm>
#include <cstring>
#include <cstdlib>
#include <cerrno>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

namespace stonks::linuxclient {
using namespace transport;
class Descriptor {
    int fd = -1;
public:
    explicit Descriptor(int value = -1) : fd(value) {}
    Descriptor(const Descriptor&) = delete;
    Descriptor& operator=(const Descriptor&) = delete;
    ~Descriptor() { reset(); }
    void reset(int value = -1) { if (fd >= 0) close(fd); fd = value; }
    int get() const { return fd; }
};

// One profile can remember multiple servers. Never enroll over a damaged or
// mismatched binding. Reserve the endpoint until this connection is drained.
class IdentityStore {
    Descriptor dir, lock;
    std::string name;
    using Bytes = std::array<unsigned char, 100>;
    static bool Private(int fd, mode_t type) {
        struct stat s{};
        return fd >= 0 && fstat(fd,&s)==0 && s.st_uid==geteuid()
            && (s.st_mode&S_IFMT)==type && !(s.st_mode&0077)
            && (type==S_IFDIR || (s.st_nlink==1 && s.st_size==sizeof(Bytes)));
    }
    static bool Child(Descriptor& dest,int parent,const char* child) {
        if (mkdirat(parent,child,0700) && errno!=EEXIST) return false;
        dest.reset(openat(parent,child,O_DIRECTORY|O_RDONLY|O_NOFOLLOW|O_CLOEXEC));
        return Private(dest.get(),S_IFDIR);
    }
    struct Record {
        Bytes data{'M','S','I',1};
        ~Record() { explicit_bzero(data.data(),data.size()); }
    };
public:
    static const char* ProfileName() noexcept {
        const char* profile=getenv("MULTISTONKS_PROFILE");
        if (!profile) return "default";
        const auto length=strnlen(profile,65);
        if (!length || length>64 ||
            std::strspn(profile,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")!=length)
            return nullptr;
        return profile;
    }
    SessionId session{};
    int ProfileDirectory() const { return dir.get(); }
    Identity world{}, host{};
    std::optional<Credential> credential;
    void Clear() {
        lock.reset(); dir.reset(); credential.reset();
        session={}; world={}; host={};
    }
    bool Open(const char* address,std::uint16_t port) {
        Clear();
        in_addr ip{};
        if (inet_pton(AF_INET,address,&ip)!=1) return false;
        const auto home=getenv("HOME");
        if (!home || *home!='/') return false;
        const auto profile=ProfileName();
        if (!profile) return false;
        const std::string id(profile);
        Descriptor base(open(home,O_RDONLY|O_CLOEXEC|O_DIRECTORY)), root;
        if (!Child(root,base.get(),".multistonks") || !Child(dir,root.get(),id.c_str())) return false;
        name=std::string(address)+"-"+std::to_string(port)+".identity";
        lock.reset(openat(dir.get(),(name+".lock").c_str(),O_RDWR|O_CREAT|O_NOFOLLOW|O_CLOEXEC|O_NONBLOCK,0600));
        if (lock.get()<0 || flock(lock.get(),LOCK_EX|LOCK_NB)) return false;
        struct stat staged{};
        if (!fstatat(dir.get(),(name+".new").c_str(),&staged,AT_SYMLINK_NOFOLLOW) || errno!=ENOENT)
            return false;
        Descriptor fd(openat(dir.get(),name.c_str(),O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK));
        if (fd.get()<0) return errno==ENOENT;
        Record record;
        auto& b=record.data;
        if (!Private(fd.get(),S_IFREG) || read(fd.get(),b.data(),b.size())!=sizeof(Bytes)
            || memcmp(b.data(),"MSI\1",4)) return false;
        credential.emplace();
        std::copy_n(b.begin()+4,16,session.begin());
        std::copy_n(b.begin()+20,16,credential->identity.begin());
        std::copy_n(b.begin()+36,32,credential->key.begin());
        std::copy_n(b.begin()+68,16,world.begin());
        std::copy_n(b.begin()+84,16,host.begin());
        return session!=SessionId{} && (world==Identity{})==(host==Identity{});
    }
    bool Save() {
        if (!credential || session==SessionId{}) return false;
        Record record;
        auto& b=record.data;
        std::copy(session.begin(),session.end(),b.begin()+4);
        std::copy(credential->identity.begin(),credential->identity.end(),b.begin()+20);
        std::copy(credential->key.begin(),credential->key.end(),b.begin()+36);
        std::copy(world.begin(),world.end(),b.begin()+68);
        std::copy(host.begin(),host.end(),b.begin()+84);
        const auto tmp=name+".new";
        // The lock excludes other writers. A crash before rename may leave a staged key.
        Descriptor fd(openat(dir.get(),tmp.c_str(),O_CREAT|O_EXCL|O_WRONLY|O_NOFOLLOW|O_CLOEXEC,0600));
        if (fd.get()<0) return false;
        if (write(fd.get(),b.data(),b.size())!=sizeof(Bytes) || fsync(fd.get())
                || renameat(dir.get(),tmp.c_str(),dir.get(),name.c_str())) {
            unlinkat(dir.get(),tmp.c_str(),0);
            return false;
        }
        return fsync(dir.get())==0;
    }
    bool Bind(const game::NativeClientPermit& permit) {
        if (!credential || credential->identity!=permit.player) return false;
        if (world!=Identity{}) return world==permit.world && host==permit.host;
        world=permit.world; host=permit.host;
        return Save();
    }
};
}
