var os = require('os');

if (os.platform() != "linux") {
  throw new Error("Only desktop Linux is supported.");
}
module.exports = require("./HostLinux");

require("./BuildCommon");
require("./BuildAndroid");
require("./BuildIOS");
require("./BuildWeb");
require("./BuildAtomicNET");
require("./BuildLint");
require("./BuildTasks");
