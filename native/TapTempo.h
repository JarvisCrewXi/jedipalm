#pragma once
#include <cmath>
namespace jedipalm {
// Tap tempo, one session at a time. The first tap after a pause starts a
// session and changes nothing, so an old tempo never leaks into a new one.
// The second tap sets the tempo from that single interval; every tap after it
// refines the tempo to the average interval across the whole session, so the
// longer you tap the closer it gets. A tap well off that average (a new tempo,
// or a missed or doubled tap) restarts the session from the previous tap, and
// a contact bounce shorter than any playable beat is ignored.
class TapTempo {
public:
 static constexpr double pauseMs=2000,bounceMs=150,tolerance=.35;
 // The tempo in BPM after this tap, or 0 when the tap only starts a session.
 double tap(double nowMs) noexcept {
  if(!open||nowMs-last>pauseMs||nowMs<last){open=true;start=last=nowMs;count=0;return 0;}
  const double gap=nowMs-last;
  if(gap<bounceMs)return 0;
  if(count>0){const double average=(last-start)/count;if(std::abs(gap-average)>tolerance*average){start=last;count=0;}}
  last=nowMs;++count;
  return 60000.*count/(last-start);
 }
private:
 double start=0,last=0;int count=0;bool open=false;
};
}
