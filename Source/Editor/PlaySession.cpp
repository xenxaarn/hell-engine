#include "PlaySession.h"
#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

extern char** environ;

PlaySession::~PlaySession()
{
    if (process_ > 0)
    {
        kill(process_, SIGKILL);
        int result;
        while (waitpid(process_, &result, 0) < 0 && errno == EINTR) {}
    }
    Clean();
}

void PlaySession::Clean()
{
    if (!directory_.empty())
    {
        unlink((directory_ + "/Scene.xml").c_str());
        rmdir(directory_.c_str());
        directory_.clear();
    }
}

bool PlaySession::Start(const std::string& executable, const std::string& preferences,
    const std::string& scene, const std::string& resources,
    const std::string& position, const std::string& rotation)
{
    if (IsRunning())
        return false;
    if (scene.empty() || scene.size() > 32 * 1024 * 1024)
    {
        status_ = "Play snapshot is empty or exceeds 32 MiB.";
        return false;
    }
    std::string pattern = preferences + "/play-XXXXXX";
    std::vector<char> path(pattern.begin(), pattern.end());
    path.push_back(0);
    char* folder = mkdtemp(path.data());
    if (!folder)
    {
        status_ = "Cannot create private Play directory: " + std::string(std::strerror(errno));
        return false;
    }
    directory_ = folder;
    const std::string scenePath = directory_ + "/Scene.xml";
    int file = open(scenePath.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    bool success = file >= 0;
    size_t offset = 0;
    while (success && offset < scene.size())
    {
        const ssize_t count = write(file, scene.data() + offset, scene.size() - offset);
        if (count < 0 && errno == EINTR)
            continue;
        if (count <= 0)
            success = false;
        else
            offset += static_cast<size_t>(count);
    }
    if (file >= 0 && close(file) != 0)
        success = false;
    if (!success)
    {
        status_ = "Cannot write Play snapshot.";
        Clean();
        return false;
    }
    std::vector<std::string> args = {executable, "--scene", scenePath,
        "--camera-position", position, "--camera-rotation", rotation};
    if (!resources.empty())
    {
        args.push_back("--resources");
        args.push_back(resources);
    }
    std::vector<char*> argv;
    for (std::string& arg : args)
        argv.push_back(const_cast<char*>(arg.c_str()));
    argv.push_back(nullptr);
    pid_t child = -1;
    const int result = posix_spawn(&child, executable.c_str(), nullptr, nullptr, argv.data(), environ);
    if (result)
    {
        status_ = "Cannot launch HellPlayer: " + std::string(std::strerror(result));
        Clean();
        return false;
    }
    process_ = child;
    stopping_ = false;
    status_ = "Player running (PID " + std::to_string(child) + "). Scene changes remain in the editor.";
    return true;
}

void PlaySession::RequestStop()
{
    if (!IsRunning() || stopping_)
        return;
    kill(process_, SIGTERM);
    stopping_ = true;
    stopTime_ = std::chrono::steady_clock::now();
    status_ = "Stopping player...";
}

bool PlaySession::Update()
{
    if (!IsRunning())
        return false;
    int result = 0;
    const pid_t child = waitpid(process_, &result, WNOHANG);
    if (child == 0 || (child < 0 && errno == EINTR))
    {
        if (stopping_ && std::chrono::steady_clock::now() - stopTime_ > std::chrono::seconds(2))
            kill(process_, SIGKILL);
        return false;
    }
    if (stopping_)
        status_ = "Player stopped.";
    else if (child < 0)
        status_ = "Player status unavailable: " + std::string(std::strerror(errno));
    else if (WIFEXITED(result))
        status_ = WEXITSTATUS(result) == 0 ? "Player closed." :
            "Player failed (exit " + std::to_string(WEXITSTATUS(result)) + "). See HellPlayer.log in editor preferences.";
    else
        status_ = "Player terminated by signal " + std::to_string(WTERMSIG(result)) + ".";
    process_ = -1;
    stopping_ = false;
    Clean();
    return true;
}
