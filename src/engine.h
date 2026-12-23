#pragma once
#define NOMINMAX
#include <windows.h>
#include <mmdeviceapi.h>
#include <atomic>
#include <thread>
#include <mutex>
#include <string>
#include <vector>
struct Device {
    std::wstring id,name,format;
};
struct Config {
    std::wstring desktop=L"",mic=L"",output=L"";
    int rate=0,buffer=20,desktopDelay=0,micDelay=0,outputDelay=0,channel=0;
    int desktopGain=100,micGain=100;
    bool micMuted=false, reconnect=true;
};
enum class State {Stopped,Starting,Running,Retrying,Error};
struct Status {
    State state=State::Stopped;
    std::wstring detail;
    bool recovered=false;
};
constexpr UINT WM_ENGINE_STATUS=WM_APP+11;
std::vector<Device> enumerateDevices(EDataFlow flow);
std::wstring defaultDevice(EDataFlow flow);
std::wstring describeDevice(const std::wstring& id,EDataFlow flow);
class Engine {
    std::thread worker_;
    HANDLE stop_=nullptr;
    HWND ui_;
    std::mutex mutex_;
    Status status_;
    void worker(Config config);
    void publish(State,const std::wstring& detail=L"",bool recovered=false);
public:
    explicit Engine(HWND hwnd);
    ~Engine();
    void start(const Config&);
    void stop();
    Status status();
    std::atomic<int> desktopGain{100},micGain{100};
    std::atomic<bool> micMuted{false},meterEnabled{false};
    std::atomic<float> peakDL{0},peakDR{0},peakML{0},peakMR{0};
};
