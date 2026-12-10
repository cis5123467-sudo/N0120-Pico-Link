import relay
payload=b'S\n'+b'a'*32+b'\n'+b'b'*16+b'\nReply with OK.'
frame=b'C\x03\x01\x00'+bytes([len(payload)])+payload
class Device:
 def ctrl_transfer(self, direction, op, value, generation, data, **kwargs):
  if op==0x68:
   return (frame if not value else frame[5+value:])[:data]
  if op==0x62:
   raise AssertionError("Legacy read must not run before the bounded read")
calls=[]
relay.chat_exchange=lambda serial, data: calls.append(data) or b'+OK'
relay.wifi_operation(Device(),object(),{})
assert calls==[payload], 'No reply: multi-packet send never reached the gateway'
