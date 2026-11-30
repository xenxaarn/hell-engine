#pragma once

#include <chrono>
#include <string>
#include <sys/types.h>

class PlaySession
{
public:
    PlaySession() = default;
    PlaySession(const PlaySession&) = delete;
    PlaySession& operator=(const PlaySession&) = delete;
    ~PlaySession();
    bool Start(const std::string& executable, const std::string& preferences,
        const std::string& scene, const std::string& resources,
        const std::string& position, const std::string& rotation);
    void RequestStop();
    bool Update();
    bool IsRunning() const { return process_ > 0; }
    const std::string& Status() const { return status_; }
    const std::string& Directory() const { return directory_; }

private:
    void Clean();
    pid_t process_ = -1;
    bool stopping_ = false;
    std::chrono::steady_clock::time_point stopTime_;
    std::string directory_;
    std::string status_;
};
