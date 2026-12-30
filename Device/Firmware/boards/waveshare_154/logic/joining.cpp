#include "boards/waveshare_154/logic/joining.h"

namespace w154 {

bool JoinAttempt::failed(int reason) {
  using platform::Join;
  linked_ = false;
  switch (reason) {
    case 201: case 210: case 211: case 212:       // no such network, or only with weaker protection than expected
      result_ = Join::NotFound;
      return ++missing_ < 2;                      // one scan can miss a beacon
    case 14: case 15: case 202: case 204:         // wrong check value, handshake timeouts, authentication failed
      // The usual sign of a wrong password. A weak signal gives the same, so one more try decides.
      result_ = Join::Refused;
      return ++refused_ < 2;
    default:
      result_ = Join::Error;                      // the access point is busy or restarting: worth the remaining time
      return true;
  }
}

}  // namespace w154
