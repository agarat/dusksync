/* The part of the Homebrew Channel's settings that its return code uses. */
#define STUB_MAGIC 0x4c4f41444b544858ull
#define STUB_ADDR_MAGIC ((u64 *) 0x80002f00)
#define STUB_ADDR_TITLE ((u64 *) 0x80002f08)
#define MY_TITLEID 0x0001000144534b53ull /* DSKS */
#define STUB_LOAD_IOS_VERSION IOS_GetVersion()
