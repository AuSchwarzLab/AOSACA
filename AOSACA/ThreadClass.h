#pragma once

class CAOSACADlg;
class CProgressDlg;

typedef enum {POKEMAT, CLOSELOOP} Thread_ID;
// CThreadClass

class CThreadClass : public CWinThread
{
	DECLARE_DYNCREATE(CThreadClass)

public:
	CThreadClass();           // protected constructor used by dynamic creation
	virtual ~CThreadClass();
	bool		InfMatrixSteps();
	Thread_ID	cur_ID;
	HANDLE		m_ehThreadExit;
	HANDLE		m_ehThreadClose;

private:
	CWinThread	*thread;

public:
	CAOSACADlg	*m_pParent;
	CProgressDlg *m_pProgressDlg;

	// AO loop timing log (LOOP_TIMING_LOG = 1 in AOSACA.ini), all times in ms
	struct LoopTimingRecord
	{
		bool	loopClosed;
		double	frameWait;		// waiting for the camera frame
		double	frameAge;		// frame trigger -> frame ready
		int		stale;			// 1: frame triggered before the last DM update, -1: unknown
		double	camTrigger;		// software trigger command
		double	camExposure;	// trigger returned -> finished buffer (exposure, readout, transfer)
		double	camCopy;		// buffer copy + background subtraction
		double	centroids;		// centroids, slopes, reconstruction (Steps_in_finding_Centroids)
		double	dm;				// compute + send DM voltages
		double	settle;			// wait after DM update
		double	optPerform;		// Opt_Perform (analysis + window updates)
		double	gui;			// frequency / refraction text fields
		double	total;
	};
	LARGE_INTEGER	m_tFrameReady;		// set in InfMatrixSteps
	LARGE_INTEGER	m_tFrameTrigger;	// camera timestamps of that frame, see CCamera_IDS
	LARGE_INTEGER	m_tFrameTriggered;
	LARGE_INTEGER	m_tFrameBuffer;
	LARGE_INTEGER	m_tFrameDone;
	volatile bool	m_bTimingReset;		// set when the loop is started, starts a new timing log
	void	AddLoopTiming(const LoopTimingRecord &rec);
	void	SaveLoopTiming();

private:
	static const int LOOP_TIMING_MAX = 1000;
	LoopTimingRecord	*m_pTiming;
	int					m_nTiming;
	CRITICAL_SECTION	m_csTiming;

public:
	virtual BOOL InitInstance(CAOSACADlg *parent);
	virtual int ExitInstance();

protected:
	DECLARE_MESSAGE_MAP()
};


