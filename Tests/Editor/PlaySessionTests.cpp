#include "PlaySession.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>

static bool Wait(PlaySession& play)
{
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (play.IsRunning() && std::chrono::steady_clock::now() < deadline)
    {
        play.Update();
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return !play.IsRunning();
}

int main(int argc, char** argv)
{
    if (argc > 1)
    {
        for (;;) pause();
    }
    unsigned failures = 0;
    const auto check = [&](bool condition, const char* name) {
        if (!condition) { std::fprintf(stderr, "FAIL: %s\n", name); ++failures; }
    };
    char pattern[] = "/tmp/hell-play-tests-XXXXXX";
    char* folder = mkdtemp(pattern);
    if (!folder) return 1;
    const std::string root(folder);
    const std::string scene = "<scene><node id=\"2\" /></scene>";
    PlaySession play;
    check(!play.Start("/bin/true", root, "", "", "0 0 0", "1 0 0 0"), "reject empty snapshot");
    check(!play.Start("/this-player-does-not-exist", root, scene, "", "0 0 0", "1 0 0 0") && play.Directory().empty(), "spawn failure cleans snapshot");
    check(play.Start(argv[0], root, scene, "folder with spaces;not-a-shell", "0 0 0", "1 0 0 0"), "launch separate process");
    const std::string directory = play.Directory();
    struct stat info = {};
    check(stat(directory.c_str(), &info) == 0 && (info.st_mode & 0777) == 0700, "private snapshot directory");
    std::ifstream file(directory + "/Scene.xml");
    const std::string saved((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    check(saved == scene, "snapshot bytes preserved");
    check(!play.Start("/bin/true", root, scene, "", "0 0 0", "1 0 0 0"), "reject concurrent Play");
    play.RequestStop();
    check(Wait(play) && access(directory.c_str(), F_OK) != 0, "Stop reaps player and cleans snapshot");
    check(play.Start("/bin/true", root, scene, "", "0 0 0", "1 0 0 0") && Wait(play) && play.Status() == "Player closed.", "normal player exit");
    check(play.Start("/bin/false", root, scene, "", "0 0 0", "1 0 0 0") && Wait(play) && play.Status().find("exit 1") != std::string::npos, "player failure reported");
    std::string shutdownDirectory;
    {
        PlaySession shutdown;
        check(shutdown.Start(argv[0], root, scene, "", "0 0 0", "1 0 0 0"), "start before editor shutdown");
        shutdownDirectory = shutdown.Directory();
    }
    check(access(shutdownDirectory.c_str(), F_OK) != 0, "editor shutdown cleans player snapshot");
    rmdir(root.c_str());
    if (!failures) std::puts("HELL_EDITOR_PLAY_TESTS_OK: 11 checks passed");
    return failures ? 1 : 0;
}
