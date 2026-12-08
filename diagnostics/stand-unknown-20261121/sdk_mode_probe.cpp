// Diagnostic ONLY for SHA256 38bfb8f84d6cdde3a94ceee03507c0366298edc9bff935ed6fb282d881f56084.
// Execute under `unshare --net`. No initRobot, connector, or sender thread is created.
// Substitute only GetState; execute the actual ARM64 library's setters/getter/safeCheck.
// The synthetic object layout comes from this exact library's disassembly.
#include <array>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <dlfcn.h>
#include <pthread.h>

alignas(16) static unsigned char state[0x240]{};
extern "C" void *fakeState(void *) asm("_ZN6mc_sdk18HighLevelConnector8GetStateEv");
extern "C" void *fakeState(void *) { return state; }
template<class T> T load(const unsigned char *p) { T v; std::memcpy(&v,p,sizeof v); return v; }
template<class T> void put(unsigned char *p, T v) { std::memcpy(p,&v,sizeof v); }

int main(int argc, char **argv) {
    assert(argc == 2);
    void *lib = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
    if (!lib) { std::fprintf(stderr,"%s\n",dlerror()); return 1; }
    auto stand = reinterpret_cast<uint32_t(*)(void*)>(dlsym(lib,"_ZN6mc_sdk6zsl_1w9HighLevel7standUpEv"));
    auto move = reinterpret_cast<uint32_t(*)(void*,float,float,float)>(dlsym(lib,"_ZN6mc_sdk6zsl_1w9HighLevel4moveEfff"));
    auto crawl = reinterpret_cast<uint32_t(*)(void*,float,float,float)>(dlsym(lib,"_ZN6mc_sdk6zsl_1w9HighLevel5crawlEfff"));
    auto lie = reinterpret_cast<uint32_t(*)(void*)>(dlsym(lib,"_ZN6mc_sdk6zsl_1w9HighLevel7lieDownEv"));
    auto passive = reinterpret_cast<uint32_t(*)(void*)>(dlsym(lib,"_ZN6mc_sdk6zsl_1w9HighLevel7passiveEv"));
    auto get = reinterpret_cast<uint32_t(*)(void*)>(dlsym(lib,"_ZN6mc_sdk6zsl_1w9HighLevel18getCurrentCtrlmodeEv"));
    assert(stand && move && crawl && lie && passive && get);
    alignas(16) unsigned char impl[0xa0]{};
    void *object[2]{impl, nullptr};
    auto mutex = reinterpret_cast<pthread_mutex_t*>(impl+0x68);
    assert(pthread_mutex_init(mutex,nullptr)==0);
    for (uint32_t mode : {0,1,3,18,51}) {
        std::memset(state,0,sizeof state);
        put(state+0x16c,mode);
        assert(get(object)==mode);
        for (int action : {0,1}) {
            std::memset(impl+0x10,0,0x28);
            uint32_t rc = action ? move(object,0,0,0) : stand(object);
            printf("raw=%u action=%s rc=%u target_mode=%u\n",mode,action?"move_zero":"stand",rc,load<uint16_t>(impl+0x2e));
            assert(rc == (action && (mode==0 || mode==51) ? 0x3007u : 0u));
            if (!rc) assert(load<uint16_t>(impl+0x2e)==(action?18:1));
        }
    }
    put(state+0x16c,uint32_t(18));
    assert(lie(object)==0 && load<uint16_t>(impl+0x2e)==51);
    printf("raw=18 action=lie_down rc=0 target_mode=%u\n",load<uint16_t>(impl+0x2e));
    assert(crawl(object,0,0,0)==0 && load<uint16_t>(impl+0x2e)==18);
    printf("raw=18 action=crawl_zero rc=0 target_mode=%u action_id=%u\n",load<uint16_t>(impl+0x2e),load<uint16_t>(impl+0x2c));
    assert(passive(object)==0 && load<uint16_t>(impl+0x2e)==0);
    puts("raw=18 action=passive rc=0 target_mode=0");
    put(state+0x38,0.2f);
    assert(stand(object)==0x3007); // SDK rejects posture switch while moving.
    assert(lie(object)==0x3007);
    assert(crawl(object,0,0,0)==0); // Crawl entry has different thresholds from stand/lie.
    put(state+0x38,2.1f);
    assert(crawl(object,0,0,0)==0x3007); // Not already in active crawl (impl + 0x54 == 0).
    put(state+0x38,0.0f); put(state+0x1f4,uint32_t(0x3001));
    assert(stand(object)==0x3001 && move(object,0,0,0)==0x3001);
    pthread_mutex_destroy(mutex);
    puts("PASS: raw states, command modes, posture velocity check, and SDK error propagation");
}
