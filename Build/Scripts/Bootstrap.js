var os = require('os');
var path = require('path');

// get the root folder
var atomicRoot = path.resolve(__dirname, "../..") + "/";

// patch in our local node_modules
process.env.NODE_PATH = atomicRoot + "Build/node_modules/";
require('module').Module._initPaths();

var fs = require('fs-extra');

// Load `jake` global
require('../node_modules/jake/lib/jake');

var config = require('./BuildConfig');
var host = require('./Host');
require('./BuildCommon');

var cmd = config._[0];

// Check that we're in a local repo and not a downloaded zip
if (!fs.existsSync(atomicRoot + ".git")) {
    console.log("\nBUILD ERROR:\n\nAtomic must be built from a local git clone for submodules and git build information.\n");
    console.log("Please see: https://github.com/AtomicGameEngine/AtomicGameEngine/wiki/Building-Atomic-from-Source");
    process.exit(1);
}

function printHelp() {

    console.log("Legacy runtime/tool tasks: --task=name");
    console.log("Native editor: cmake --preset linux-hell-editor && cmake --build --preset linux-hell-editor");

    process.exit(0);
}

if (config["help"]) {
    printHelp();
}

if (config["lint"]) {
    var lintTask = jake.Task['build:lint'];
    lintTask.invoke();
}

if (config["task"]) {

    var task = jake.Task[config["task"]];

    if (!task) {
        console.log("\nBUILD ERROR:\n\nUnknown task: " + config["task"] + "\n");
        process.exit(1);
    }

    cmd = "";
    task.invoke();
}

if (cmd == "buildeditor") {
    console.error("The legacy editor was removed. Run cmake --preset linux-hell-editor and cmake --build --preset linux-hell-editor.");
    process.exit(1);
}
