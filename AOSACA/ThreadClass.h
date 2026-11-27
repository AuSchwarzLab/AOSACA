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
	HANDLE		m_ehDMSettleTest;		// starts the DM settling measurement
	CString		m_strDMSettleResult;	// its summary, read by the GUI after UPDATE_DMSETTLE_DONE

private:
	CWinThread	*thread;

public:
	CAOSACADlg	*m_pParent;
	CProgressDlg *m_pProgressDlg;

public:
	virtual BOOL InitInstance(CAOSACADlg *parent);
	virtual int ExitInstance();

protected:
	DECLARE_MESSAGE_MAP()
};


