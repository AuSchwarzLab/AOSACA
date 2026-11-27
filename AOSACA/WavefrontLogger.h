#pragma once

#include <deque>

// One processed WFS frame
struct WFLogRecord
{
	double	time_ms;					// since start of the measurement
	bool	loopClosed;
	short	spotsFound;
	double	rms;						// RMS as shown in the GUI
	double	z[MAX_TERM_NUMBER];			// Zernike coefficients j = 1..MAX_TERM_NUMBER
};

// Writes Zernike coefficients of processed WFS frames to a CSV file.
// AddFrame() is called from the AO thread and only queues the data,
// file writing happens in a separate thread so the loop is never blocked.
class CWavefrontLogger
{
public:
	CWavefrontLogger();
	~CWavefrontLogger();

	// nAverage = 0: continuous logging of every frame until Stop()
	// nAverage > 0: single measurement, average of nAverage frames, stops by itself
	//               and posts WM_WFLOG_DONE to hNotify
	bool	Start(int nAverage, HWND hNotify);
	void	Stop();
	bool	IsActive() const { return m_hThread != NULL; }
	CString	GetFileName() const { return m_strFileName; }
	CString	GetShortName() const { return m_strFileName.Mid(m_strFileName.ReverseFind('\\') + 1); }
	long	GetFrameCount() const { return m_nFrames; }

	void	AddFrame();		// AO thread: queue the current measurement

private:
	static DWORD WINAPI WriterThread(LPVOID pParam);
	CStringA	BuildHeader();
	void		WriteRow(FILE* fp, const WFLogRecord& rec, long frame);

	CRITICAL_SECTION		m_cs;
	std::deque<WFLogRecord>	m_queue;
	HANDLE			m_hThread;
	HANDLE			m_ehData;
	HANDLE			m_ehStop;
	FILE			*m_fp;
	volatile LONG	m_bAccept;		// AddFrame accepts new frames
	volatile LONG	m_nFrames;		// frames written (continuous) / collected (single)
	int				m_nAverage;
	int				m_nQueued;		// frames queued, AO thread only
	LARGE_INTEGER	m_tStart;
	HWND			m_hNotify;
	CString			m_strFileName;
	CStringA		m_strHeader;
};
