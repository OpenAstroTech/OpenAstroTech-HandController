#pragma once
#include "JogController.hpp"

// Adapts the OledMenu rotary encoder to the narrow input surface that
// JogController polls. A template over the encoder type (it needs
// isUpPressed/isDownPressed/isSelectPressed/getSelectPressDuration) so the
// host tests can drive it with a fake: the native test env does not link
// OledMenu.
//
// JogController reads selectDown() and then selectUp() in every tick, both
// derived from the same button level. Each edge therefore keeps its own
// memory of that level: with one shared flag the down poll consumed the
// release before the up poll could see it, and no click ever registered.
template <class EncoderT>
class RotaryAsJogInput : public JogInput
{
public:
    void begin(EncoderT* encoder) { _encoder = encoder; }

    // Starts a session. The menu fires on button-down, so the press that
    // opened jog is usually still held: it must produce neither a press
    // edge nor a release edge. Detents latched during menu navigation are
    // dropped.
    void beginSession()
    {
        _downEdgeTracker = pressed();  // a held opening press counts as seen
        _upEdgeTracker = false;        // so its release reports nothing
        if (_encoder != nullptr)
        {
            while (_encoder->isUpPressed()) {}
            while (_encoder->isDownPressed()) {}
        }
    }

    bool upPulse() override { return _encoder != nullptr && _encoder->isUpPressed(); }
    bool downPulse() override { return _encoder != nullptr && _encoder->isDownPressed(); }

    bool selectDown() override
    {
        const bool down = pressed();
        const bool edge = down && !_downEdgeTracker;
        _downEdgeTracker = down;
        return edge;
    }

    bool selectUp() override
    {
        const bool down = pressed();
        const bool edge = !down && _upEdgeTracker;
        _upEdgeTracker = down;
        return edge;
    }

    unsigned long selectHeldMs(unsigned long now) override
    {
        (void) now;
        return _encoder != nullptr ? _encoder->getSelectPressDuration() : 0;
    }

private:
    bool pressed() const { return _encoder != nullptr && _encoder->isSelectPressed(); }

    EncoderT* _encoder = nullptr;
    bool _downEdgeTracker = false;  // level seen by the last selectDown()
    bool _upEdgeTracker = false;    // level seen by the last selectUp()
};
