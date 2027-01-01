// eemacs::app — the browser's connections, in a process of their own beside the
// tab's (web-net.el starts it: `eemacs --web-net`). It lives as long as the tab,
// so a connection made for a page serves its pictures and the next page too,
// and what comes is handed on as it comes.
//
// Both ways a message is a line that says how long it is, then that many bytes.
//   in:  LEN\n   lines "KEY VALUE" (id, url, method, header, stream 1, cancel),
//                an empty line, the body to send
//   out: h ID LEN\n  the answer's status line and headers
//        d ID LEN\n  bytes of its body: all of them, or what is new (stream 1)
//        e ID LEN\n  "CODE WHY": it is over; 0 when it went well
#pragma once

#include <string>

namespace eemacs::app::web_net {

inline constexpr const char* kChild = "--web-net";

/// The process itself; 2 at once when there is no libcurl it could use.
[[nodiscard]] int child();

/// This program's file, for whoever starts one.
[[nodiscard]] std::string program();

} // namespace eemacs::app::web_net
