#pragma once

namespace SCMiner {

// The CPU time this process has used so far - every thread, user and
// kernel - in milliseconds; 0 where the system does not say. Two calls
// around a piece of work give what the machine paid for it, which the
// wall clock does not: a look on six threads costs about twice its time.
double processCpuMs();

}  // namespace SCMiner
