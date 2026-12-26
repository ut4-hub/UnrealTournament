Test tools for voice, friends and chat (private repo). Nothing here ships.
Needs a private master, a private hub with the test server build and test clients built with UT_VOICE_TEST_CAPTURE=1.
run_clients.sh   starts real clients on a client host (env CLIENT_SSH, HUB_ADDR, WORK); scen/ holds the timed scripts
voice_windows.py / voice_analyze.py   turn the client logs into who-heard-whom tables
friends_rest.py, xmpp_*.py, xmpplib.py   master friends API and chat server checks
Account passwords and codes live in a local secrets folder that is never committed.
