#include <cassert>
#include "pico_mailbox.h"

int main() {
  PicoMailbox mailbox;
  assert(mailbox.state(1) == PicoLinkWaitingMac);
  mailbox.observe(10);
  assert(mailbox.state(11) == PicoLinkReady);
  mailbox.ping(0x10203040, 100);
  assert(mailbox.state(101) == PicoLinkQueued);
  assert(mailbox.nonce() == 0x10203040);

  mailbox.reply(0x10203040, 101);
  assert(mailbox.state(102) == PicoLinkQueued);
  mailbox.deliver();
  mailbox.reply(0x10203041, 103);
  assert(mailbox.state(104) == PicoLinkWaitingPico);
  mailbox.reply(0x10203040, 105);
  assert(mailbox.state(106) == PicoLinkReply);
  assert(mailbox.nonce() == 0);

  mailbox.ping(2, 1000);
  mailbox.deliver();
  assert(mailbox.state(3000) == PicoLinkWaitingMac);
  mailbox.observe(3001);
  assert(mailbox.state(3001) == PicoLinkWaitingPico);
  mailbox.observe(11000);
  assert(mailbox.state(11000) == PicoLinkReady);
  mailbox.reply(2, 11001);
  assert(mailbox.state(11001) == PicoLinkReady);
}
