// hanlinyue free3 keyboard: ac636n (br25)
// no console, uart or usb yet: the firmware runs from ram in the mask rom's download mode
// (make send), the output is read back from the result block (src/soc/ac636n/result.hpp)
#define CONFIG_SOC_AC636N 1

#define CONFIG_APP "coop-test"
