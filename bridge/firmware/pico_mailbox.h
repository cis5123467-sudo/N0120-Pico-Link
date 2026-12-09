#pragma once
#include "pico_link.h"

class PicoMailbox {
 public:
  PicoLinkState state(uint64_t now) {
    if (m_pending && now - m_requestedAt >= 10000) {
      m_pending = false;
      m_delivered = false;
    }
    if (m_reply) {
      return PicoLinkReply;
    }
    if (!m_macSeen || now - m_lastMac >= 2000) {
      return PicoLinkWaitingMac;
    }
    if (!m_pending) {
      return PicoLinkReady;
    }
    return m_delivered ? PicoLinkWaitingPico : PicoLinkQueued;
  }

  void ping(uint32_t nonce, uint64_t now) {
    if (!nonce) {
      return;
    }
    m_nonce = nonce;
    m_requestedAt = now;
    m_pending = true;
    m_delivered = false;
    m_reply = false;
  }

  void observe(uint64_t now) {
    m_lastMac = now;
    m_macSeen = true;
  }

  void deliver() { m_delivered = m_pending; }

  void reply(uint32_t nonce, uint64_t now) {
    if (state(now) == PicoLinkWaitingPico && nonce == m_nonce) {
      m_pending = false;
      m_reply = true;
    }
  }

  uint32_t nonce() const { return m_pending ? m_nonce : 0; }

 private:
  uint64_t m_lastMac = 0;
  uint64_t m_requestedAt = 0;
  uint32_t m_nonce = 0;
  bool m_macSeen = false;
  bool m_pending = false;
  bool m_delivered = false;
  bool m_reply = false;
};
