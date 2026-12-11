// When the Desktop Duplication is asked for again after DuplicateOutput failed
// (DxgiCapture). The rule alone, without D3D - HRESULTs and times as plain
// numbers - so the self-test checks it on both platforms.
//
// Windows refuses the duplication (E_ACCESSDENIED) while a secure desktop is
// up - a UAC prompt, Ctrl+Alt+Del, the lock screen - and the picture is black
// at that moment. Until 7d64d01 one refusal turned the duplication off for the
// whole run: GDI from then on, and on an HDR display GDI cuts the highlights
// to white (11 Dec: signature figures as white as their plate, no signature
// read in 12 minutes). Now GDI serves meanwhile, and the duplication is asked
// for again after a wait: FIRST_WAIT_S, doubled with each refusal in a row up
// to LONGEST_WAIT_S (a machine that always refuses costs one try a minute),
// back to the first step after a success. A display that cannot be duplicated
// at all (DXGI_ERROR_UNSUPPORTED) and no DXGI factory stay off for the run, as
// before; any other failure may be tried again at once, as before.
#pragma once

#include <cstdint>
#include <string>

namespace SCMiner {

class DuplicationRetry {
public:
    static constexpr double FIRST_WAIT_S = 2.0;
    static constexpr double LONGEST_WAIT_S = 60.0;
    // the HRESULTs it tells apart (winerror.h), as signed 32-bit numbers
    static constexpr std::int32_t REFUSED = static_cast<std::int32_t>(0x80070005u);       // E_ACCESSDENIED
    static constexpr std::int32_t UNSUPPORTED = static_cast<std::int32_t>(0x887A0004u);   // DXGI_ERROR_UNSUPPORTED

    // Whether DuplicateOutput may be asked at `now` (seconds, the caller's clock)
    bool mayTry(double now) const;
    // DuplicateOutput answered `hr` at `now`
    void failed(std::int32_t hr, double now);
    // No DXGI factory to ask: off for the run
    void noFactory();
    // A duplication was made: a refusal after it waits FIRST_WAIT_S again
    void succeeded();
    bool never() const { return never_; }
    // the wait the last refusal set (0: no refusal since the last success)
    double wait() const { return wait_; }
    // For the capture's note: ", asked again in <n> s", ", not asked again
    // this run" or nothing
    std::string after() const;

private:
    bool never_ = false;
    double nextAt_ = 0.0;   // not asked before this
    double wait_ = 0.0;
};

// An HRESULT as Windows' documentation writes it: 0x and eight hex digits
std::string hresultText(std::int32_t hr);

}  // namespace SCMiner
