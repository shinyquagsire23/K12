#pragma once

// One per-creature visibility-list entry, shared by the client and server halves of the engine.

struct CSWVisibilityNode {
    unsigned long long m_objectId;
    union {
        unsigned char m_flags;
        struct {
            unsigned char m_bSeen : 1;
            unsigned char m_bHeard : 1;
            unsigned char : 2;
            unsigned char m_bInactive : 1;
        } m_bits;
    };

    CSWVisibilityNode() : m_objectId(OBJECT_INVALID), m_flags(0) {}
};
