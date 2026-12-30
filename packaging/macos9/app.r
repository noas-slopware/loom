#include "Processes.r"
#include "CodeFragments.r"
#include "MacTypes.r"

resource 'cfrg' (0) {
	{
		kPowerPCCFragArch, kIsCompleteCFrag, kNoVersionNum, kNoVersionNum,
		2*1024*1024, kNoAppSubFolder,	/* the stack */
		kApplicationCFrag, kDataForkCFragLocator, kZeroOffset, kCFragGoesToEOF,
		CFRAG_NAME
	}
};

type 'carb' {
};

resource 'carb' (0) {
};

resource 'SIZE' (-1) {
	reserved,
	acceptSuspendResumeEvents,
	reserved,
	canBackground,
	doesActivateOnFGSwitch,
	backgroundAndForeground,
	dontGetFrontClicks,
	ignoreChildDiedEvents,
	is32BitCompatible,
	isHighLevelEventAware,
	onlyLocalHLEvents,
	notStationeryAware,
	dontUseTextEditServices,
	reserved,
	reserved,
	reserved,
	160 * 1024 * 1024,
	96 * 1024 * 1024
};

/* The Finder: Loom's icon, and any file or folder can be dropped on it. */
#include "icon.r"

data 'Loom' (0) {
	$"00"
};

data 'FREF' (128) {
	"APPL" $"0000 00"
};
data 'FREF' (129) {
	"****" $"0001 00"
};
data 'FREF' (130) {
	"fold" $"0002 00"
};
data 'FREF' (131) {
	"disk" $"0003 00"
};

data 'BNDL' (128) {
	"Loom" $"0000 0001"
	"ICN#" $"0000 0000 0080"
	"FREF" $"0003 0000 0080 0001 0081 0002 0082 0003 0083"
};

/* The Finder's Get Info. */
resource 'vers' (1) {
	VERS_MAJOR, VERS_MINOR, VERS_STAGE, VERS_BUILD, 0, VERS_SHORT, VERS_SHORT
};
resource 'vers' (2) {
	VERS_MAJOR, VERS_MINOR, VERS_STAGE, VERS_BUILD, 0, VERS_SHORT, "Loom Legacy"
};
