#pragma once

// entry point of the app (apps/<CONFIG_APP>), called by the soc startup code after
// the memory, clocks, console and enabled drivers are initialized
auto app_main() -> void;
