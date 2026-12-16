// USB serial commands for checking the remote (115200 baud, Newline):
//   info?    firmware version and settings
//   stick?   10 s of live stick values: raw ADC, centre, what is sent to the robot, direction
//   battery? battery voltage and percent
#pragma once
namespace debug {
void banner();   // printed at start
void poll();     // every loop
}  // namespace debug
