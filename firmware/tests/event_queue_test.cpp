#include "event_queue.h"
#include <cassert>
#include <iostream>
using namespace matrix;
Event make(const char* id, uint8_t prio, uint32_t now, uint32_t duration=1000, bool hold=false) {
  Event e; e.id=id; e.priority=prio; e.durationMs=e.remainingMs=duration; e.ttlAt=now+duration+30000; e.hold=hold; return e;
}
int main() {
  EventQueue q;
  assert(q.receive(make("door",70,0,5000,true),0)==Admission::displayed);
  assert(q.receive(make("bell",60,100),100)==Admission::queued);
  assert(q.receive(make("p2000",100,200,500),200)==Admission::displayed);
  assert(q.current()->id=="p2000");
  assert(q.receive(make("door",70,201,5000,true),201)==Admission::duplicate);
  q.tick(700); assert(q.current()->id=="door");
  assert(q.cancel("door",800)); assert(q.current()->id=="bell");
  q.tick(1800); assert(!q.current());
  q.receive(make("first",40,2000,1000),2000);
  q.receive(make("second",40,2001,1000),2001);
  q.tick(3000); assert(q.current()->id=="second");
  q.clear(3001); assert(!q.current() && q.pending().empty());
  q.receive(make("resume",40,4000,1000),4000);
  q.receive(make("urgent",90,4500,1000),4500);
  q.tick(5500); assert(q.current()->id=="resume");
  q.tick(5999); assert(q.current()); q.tick(6000); assert(!q.current());
  const uint32_t wrap=0xfffffff0u;
  q.receive(make("wrap",40,wrap,100),wrap);
  q.tick(30); assert(q.current()); q.tick(84); assert(!q.current());
  q.receive(make("active",80,100,1000,true),100);
  for(unsigned i=0;i<8;i++){ auto id=std::to_string(i); assert(q.receive(make(id.c_str(),30,100),100)==Admission::queued); }
  assert(q.receive(make("overflow",30,100),100)==Admission::full);
  assert(q.receive(make("higher",60,100),100)==Admission::queued);
  assert(q.pending().size()==8);
  assert(q.cancel("higher",100));
  q.skip(100); assert(q.current()->id=="0");
  q.clear(101);
  q.receive(make("door",70,200,100,true),200);
  auto stale=make("preview",10,200); stale.ttlAt=201;
  q.receive(stale,200);
  q.tick(500000);
  assert(q.current()->id=="door" && q.pending().empty());
  q.receive(make("alarm",100,500001),500001);
  assert(q.cancel("door",500002) && q.current()->id=="alarm");
  q.skip(500003);
  for(unsigned i=0;i<60;i++) {
    q.receive(make("test",1,500010+i),500010+i);
    q.clear(500010+i);
  }
  assert(q.history().size()==EventQueue::MAX_HISTORY);
  std::cout << "Event queue tests passed\n";
}
