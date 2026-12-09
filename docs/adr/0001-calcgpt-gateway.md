# Route CalcGPT requests through a multi-provider gateway

CalcGPT v1 uses the Mac as a USB relay between the calculator and the Pico. The Pico makes the HTTPS request over Wi-Fi to a webserver which manages OpenAI, Claude and Gemini credentials and model selection. This keeps provider credentials off the calculator and Pico while giving the native Epsilon app one API to call.

For v1 the gateway runs on the Mac. Provider credentials and model selection live in local server configuration. The gateway stores multiple chats and their transcripts on the Mac. The calculator opens the chat list with VAR and shows an animated three-dot indicator while waiting for a reply.

The Pico authenticates with a revocable device token over verified HTTPS. Active provider and model are configured on the Mac and omitted from the calculator UI. CalcGPT reopens the last active chat. VAR opens New chat and recently active chats titled from the first message. Exam mode disables CalcGPT, including access to saved chats.

The server retains the full transcript and paginates it for the calculator. When the context budget is exceeded, older messages are summarised for model input while recent exchanges remain verbatim. A reconnect checks the original request ID for its result. The first integration test uses a mock provider before any live API calls.
