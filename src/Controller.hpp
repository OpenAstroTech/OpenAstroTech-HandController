#pragma once
#include <Arduino.h>
#include <WString.h>

#include "MessageJob.hpp"
#include "InputDevice.hpp"

enum ControllerState
{
    Idle,
    AwaitingReply,
};


class Controller {
    String _lastGX;
    long _lastGXTime = 0;
    String _lastXGM;
    // The mount's hour angle (:GH# reply, compact HHMMSS#) for the Setup
    // menu's HA editors; empty until the first reply.
    String _lastHA;
    long _lastHATime = 0;
    String _commandReply;
    ControllerState _status;
    IInputDevice* _inputDevice;

public:
    Controller(IInputDevice* inputDevice);
    MessageJob* timeslice();
    void setReply(String reply);
    void setLastGX(String status, long timestamp);
    void setLastXGM(String hardwareInfo);
    void setLastHA(String hourAngle, long timestamp) { _lastHA = hourAngle; _lastHATime = timestamp; }

    String getReply() const { return _commandReply; }
    String getLastGX() const { return _lastGX; }
    long getLastGXTime() const { return _lastGXTime; }
    // The mount's :XGM# hardware profile, cached for the menu's hardware
    // gating (MenuDefinition). Empty until the first reply.
    String getLastXGM() const { return _lastXGM; }
    String getLastHA() const { return _lastHA; }
    long getLastHATime() const { return _lastHATime; }
};
