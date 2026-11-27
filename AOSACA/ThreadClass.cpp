// ThreadClass.cpp : implementation file
//

#include "stdafx.h"
#include "AOSACA.h"
#include "ThreadClass.h"
#include <MMSystem.h>

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

extern AOSACAParams		*g_AOSACAParams;
extern CCamera_IDS		*g_camera;
extern CCentroid		*g_centroids;
extern COptCalc			*g_optcalc;
extern CControlPanelDlg	*g_controlpanel;
extern CWavefrontLogger	*g_wflogger;

// CThreadClass
UINT Run_DMAOLoop(LPVOID pParam); //Main Thread

IMPLEMENT_DYNCREATE(CThreadClass, CWinThread)

CThreadClass::CThreadClass()
{
	thread = NULL;
	m_tFrameReady.QuadPart = 0;
	m_tFrameTrigger.QuadPart = 0;
	m_bTimingReset = false;
	m_pTiming = new LoopTimingRecord[LOOP_TIMING_MAX];
	m_nTiming = 0;
	InitializeCriticalSection(&m_csTiming);
}

CThreadClass::~CThreadClass()
{
	delete [] m_pTiming;
	DeleteCriticalSection(&m_csTiming);
}

void CThreadClass::AddLoopTiming(const LoopTimingRecord &rec)
{
	if (!g_AOSACAParams->LOOP_TIMING_LOG)
		return;
	EnterCriticalSection(&m_csTiming);
	if (m_bTimingReset)
	{
		m_nTiming = 0;
		m_bTimingReset = false;
	}
	bool full = false;
	if (m_nTiming < LOOP_TIMING_MAX)
	{
		m_pTiming[m_nTiming++] = rec;
		full = (m_nTiming == LOOP_TIMING_MAX);
	}
	LeaveCriticalSection(&m_csTiming);
	if (full)
		SaveLoopTiming();
}

// Writes the collected iterations to measurements\loop_timing_<date>.csv and clears the log
void CThreadClass::SaveLoopTiming()
{
	EnterCriticalSection(&m_csTiming);
	if (m_nTiming > 0)
	{
		CString folder = g_AOSACAParams->g_stAppHomePath + _T("measurements\\");
		CreateDirectory(folder, NULL);
		SYSTEMTIME st;
		GetLocalTime(&st);
		CString filename;
		filename.Format(_T("%sloop_timing_%04d-%02d-%02d_%02d-%02d-%02d.csv"), (LPCTSTR)folder,
			st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
		FILE *fp = NULL;
		_tfopen_s(&fp, filename, _T("w"));
		if (fp)
		{
			fprintf(fp, "# AOSACA loop timing, all times in ms\n");
			fprintf(fp, "# exposure_ms = %d\n", g_AOSACAParams->EXPOSURE_MS);
			fprintf(fp, "# stale = 1: frame was triggered before the last DM update, -1: no DM update yet / loop open\n");
			fprintf(fp, "# cam_trigger: trigger command, cam_exposure: trigger -> finished buffer, cam_copy: copy + background\n");
			fprintf(fp, "iteration,loop_closed,frame_wait,frame_age,stale,cam_trigger,cam_exposure,cam_copy,"
				"centroids,dm,settle,opt_perform,gui,total\n");
			for (int i = 0; i < m_nTiming; i++)
			{
				const LoopTimingRecord &r = m_pTiming[i];
				fprintf(fp, "%d,%d,%.3f,%.3f,%d,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f\n", i, r.loopClosed ? 1 : 0,
					r.frameWait, r.frameAge, r.stale, r.camTrigger, r.camExposure, r.camCopy,
					r.centroids, r.dm, r.settle, r.optPerform, r.gui, r.total);
			}
			fclose(fp);
		}
		m_nTiming = 0;
	}
	LeaveCriticalSection(&m_csTiming);
}

BOOL CThreadClass::InitInstance(CAOSACADlg *parent)
{
	// TODO:  perform and per-thread initialization here
	m_pParent = parent;
	m_ehThreadExit = CreateEvent(NULL, FALSE, FALSE, _T("THREAD_EXIT_EVENT"));
	m_ehThreadClose = CreateEvent(NULL, FALSE, FALSE, _T("CLOOP_THREAD_CLOSE_EVENT"));
	AfxBeginThread(Run_DMAOLoop, this, THREAD_PRIORITY_NORMAL,0,0,NULL);
	return TRUE;
}

int CThreadClass::ExitInstance()
{
	// TODO:  perform any per-thread cleanup here
	if (g_AOSACAParams->g_bPokeMatGeneration || g_AOSACAParams->g_bCloseLoopThread)
	{
		ResetEvent(g_AOSACAParams->g_ehPokeThread);
		ResetEvent(g_AOSACAParams->g_ehCLoopThread);
		g_AOSACAParams->g_bPokeMatGeneration = g_AOSACAParams->g_bCloseLoopThread = false;
	}
	SetEvent(m_ehThreadClose);
	::WaitForSingleObject(m_ehThreadExit, 100);
	CloseHandle(m_ehThreadExit);
	CloseHandle(m_ehThreadClose);
	SetEvent(g_AOSACAParams->g_ehCLoopShutdown);
	return CWinThread::ExitInstance();
}

BEGIN_MESSAGE_MAP(CThreadClass, CWinThread)
END_MESSAGE_MAP()


// CThreadClass message handlers
bool CThreadClass::InfMatrixSteps()
{		
	::WaitForSingleObject(g_AOSACAParams->g_ehCamNewFrame, INFINITE);
	QueryPerformanceCounter(&m_tFrameReady);
	m_tFrameTrigger = g_camera->m_tFrameTrigger;
	m_tFrameTriggered = g_camera->m_tFrameTriggered;
	m_tFrameBuffer = g_camera->m_tFrameBuffer;
	m_tFrameDone = g_camera->m_tFrameDone;

	if(!m_pParent->Steps_in_finding_Centroids() && (g_AOSACAParams->g_bPokeMatGeneration || g_AOSACAParams->g_bControlON)) 
		return false;

	return true;
}

// just for testing purposes
#include <iomanip> 
void SaveSlopesToFile(const std::string& filename, double* slopes, int length)
{
	std::ofstream ofs(filename);
	if (!ofs.is_open()) return;

	ofs << std::fixed << std::setprecision(8);
	for (int i = 0; i < length; ++i)
	{
		ofs << slopes[i] << "\n";
	}
	ofs.close();
}

// QueryPerformanceCounter ticks to ms
static double TicksToMs(LONGLONG ticks)
{
	return double(ticks) * 1000. / double(g_AOSACAParams->m_lnFreq);
}

UINT Run_DMAOLoop(LPVOID pParam)
{
	CThreadClass *parent = (CThreadClass *)pParam;
	LARGE_INTEGER tCentroids, tDM, tSettle, tOpt, tEnd;
	LARGE_INTEGER tLastDM;	// last DM update in closed loop, for the stale frame check
	tLastDM.QuadPart = 0;
	CThreadClass::LoopTimingRecord timing;
	long cent_unmatch = 0;
	double telapse = 0.;
	CString text;
	CString errBuff;
	HANDLE hThreadEvents[3];
	hThreadEvents[0] = g_AOSACAParams->g_ehPokeThread;
	hThreadEvents[1] = g_AOSACAParams->g_ehCLoopThread;
	hThreadEvents[2] = parent->m_ehThreadClose;	
	static double elapsedTimes[10] = { 0.0 };
	static int elapsedIndex = 0;
	static bool bufferFull = false;
	
	LARGE_INTEGER time1;
	LARGE_INTEGER time2;
	CEvent WaitEvent;
	short waitTimePMG = 120;
	short waitTimeCL = 20;

	bool bRunThread = true;
	//__int64 tstart;
	do
	{
		switch(::WaitForMultipleObjects(3, hThreadEvents, FALSE, INFINITE))
		{
		case WAIT_OBJECT_0: // Influence matrix computation
			{				
				bool status = true;
				int CentSize, i, j, k;
				double *m_dvTempPhi1, *m_dvTempPhi2;
				double	**m_dmTempInfMat;
				double *m_dvTempWaveZ1, *m_dvTempWaveZ2;  //for Zernike P_mat 10/20/2015
				double **m_dmTempInfMat_Zernike;  //for Zernike P_mat 10/20/2015
				status = true;
				CentSize = g_centroids->get_TotalCentCount()<<1;
				m_dvTempPhi1 = new double[CentSize];
				memset(m_dvTempPhi1, 0, CentSize*sizeof(double));
				m_dvTempPhi2 = new double[CentSize];
				memset(m_dvTempPhi2, 0, CentSize*sizeof(double));		
				m_dmTempInfMat = new double*[g_AOSACAParams->DM_POKE_MAT_ITER];

				m_dvTempWaveZ1 = new double[MAX_TERM_NUMBER]; //for Zernike P_mat added by Jim 10/20/2015
				memset(m_dvTempWaveZ1, 0, MAX_TERM_NUMBER*sizeof(double));  //for Zernike P_mat by Jim10/20/2015
				m_dvTempWaveZ2 = new double[MAX_TERM_NUMBER];  //for Zernike P_mat by Jim 10/20/2015
				memset(m_dvTempWaveZ2, 0, MAX_TERM_NUMBER*sizeof(double));  //for Zernike P_mat by Jim 10/20/2015
				m_dmTempInfMat_Zernike = new double*[g_AOSACAParams->DM_POKE_MAT_ITER];   //for Zernike P_mat by Jim 10/20/2015

				g_optcalc->UpdateDMMaxDeflection(g_AOSACAParams->DM_POKE_MAT_MAX_DEF);

				for (i=0;i<g_AOSACAParams->DM_POKE_MAT_ITER;i++)
				{
					m_dmTempInfMat[i] = new double[g_AOSACAParams->NUMACTS*CentSize];
					memset(m_dmTempInfMat[i], 0, (g_AOSACAParams->NUMACTS*CentSize)*sizeof(double));

					m_dmTempInfMat_Zernike[i] = new double[g_AOSACAParams->NUMACTS*MAX_TERM_NUMBER];  //for Zernike P_mat by Jim 10/20/2015
					memset(m_dmTempInfMat_Zernike[i], 0, (g_AOSACAParams->NUMACTS*MAX_TERM_NUMBER)*sizeof(double));  //for Zernike P_mat by Jim 10/20/2015

				}

				//Check if refraction is applied
				if (g_AOSACAParams->g_bCPreCorrApply)
				{
					g_AOSACAParams->g_bCPreCorrApply = false;
					g_optcalc->UpdateDMFlatData();
					(parent->m_pParent)->PostMessage(WM_UPDATE_WINDOW, 0, UPDATE_DMVMAP_WINDOW);
					g_AOSACAParams->g_bCPreCorrApply = true;
				}

				g_optcalc->Send_Voltages(BIAS_BIT);
				//g_optcalc->Send_Voltages(ABS_ZERO_BIT);
				std::ostringstream fname;

				for (k=0; k<g_AOSACAParams->DM_POKE_MAT_ITER && status && g_AOSACAParams->g_bPokeMatGeneration; k++)
				{
					//do poke matrix generation steps		
					for(j=0;j<g_AOSACAParams->NUMACTS && g_AOSACAParams->g_bPokeMatGeneration && status;j++)
					{// - calculate phi for each actuator									
						g_optcalc->SetActuator(j,MAX_BIT);	// pull					
						::WaitForSingleObject(WaitEvent, waitTimePMG);
						(parent->m_pParent)->PostMessage(WM_UPDATE_WINDOW, 0, UPDATE_DMVMAP_WINDOW);
						SetEvent(g_AOSACAParams->g_ehCamSnap);
						if (status = parent->InfMatrixSteps()) {
							g_centroids->CalcSlopes(m_dvTempPhi1, true);
							fname.str(""); fname.clear();
							fname << "./poke_matrix_slopes/" << k << "_" << j << "_pull.txt";
							SaveSlopesToFile(fname.str(), m_dvTempPhi1, CentSize);
						}
						(parent->m_pParent)->Opt_Perform();	
						g_optcalc->get_ZCoeffs_all(m_dvTempWaveZ1, MAX_TERM_NUMBER) ;   //for Zernike P_mat by Jim 10/20/2015

						g_optcalc->SetActuator(j,BIAS_BIT);	// - apply bias to DM
						//g_optcalc->Send_Voltages(ABS_ZERO_BIT);
						::WaitForSingleObject(WaitEvent, waitTimePMG);					
						g_optcalc->SetActuator(j,MIN_BIT);	// push					
						::WaitForSingleObject(WaitEvent, waitTimePMG);
						(parent->m_pParent)->PostMessage(WM_UPDATE_WINDOW, 0, UPDATE_DMVMAP_WINDOW);
						SetEvent(g_AOSACAParams->g_ehCamSnap);
						if (status = parent->InfMatrixSteps()) {
							g_centroids->CalcSlopes(m_dvTempPhi2, true);
							fname.str(""); fname.clear();
							fname << "./poke_matrix_slopes/" << k << "_" << j << "_push.txt";
							SaveSlopesToFile(fname.str(), m_dvTempPhi2, CentSize);
						}
						(parent->m_pParent)->Opt_Perform();

						g_optcalc->get_ZCoeffs_all(m_dvTempWaveZ2, MAX_TERM_NUMBER) ;  //for Zernike P_mat by Jim 10/20/2015
						g_optcalc->SetActuator(j,BIAS_BIT);	// - apply bias to DM
						//g_optcalc->Send_Voltages(ABS_ZERO_BIT);
						::WaitForSingleObject(WaitEvent, waitTimePMG);
						VD_subV( &m_dmTempInfMat[k][j*CentSize], m_dvTempPhi2, m_dvTempPhi1, CentSize );
						VD_divC( &m_dmTempInfMat[k][j*CentSize], &m_dmTempInfMat[k][j*CentSize], CentSize, 2.*g_optcalc->get_MinBit());

						VD_subV( &m_dmTempInfMat_Zernike[k][j*MAX_TERM_NUMBER], m_dvTempWaveZ2, m_dvTempWaveZ1, MAX_TERM_NUMBER ); //for Zernike P_mat by Jim 10/20/2015
						VD_divC( &m_dmTempInfMat_Zernike[k][j*MAX_TERM_NUMBER], &m_dmTempInfMat_Zernike[k][j*MAX_TERM_NUMBER], MAX_TERM_NUMBER, 2.*g_optcalc->get_MinBit());//for Zernike P_mat by Jim 10/20/2015

						if (parent->m_pProgressDlg && ::IsWindow(parent->m_pProgressDlg->GetSafeHwnd()))
						{
							parent->m_pProgressDlg->PostMessage(WM_UPDATE_WINDOW, 0, UPDATE_PGB_WINDOW);
						}
						//(parent->m_pParent)->PostMessage(WM_UPDATE_WINDOW, 0, UPDATE_WINDOW);
					}
				}

				//Check if refraction is applied and revert back to refraction deflections
				if (g_AOSACAParams->g_bCPreCorrApply)
				{
					g_optcalc->UpdateDMFlatData();
					(parent->m_pParent)->PostMessage(WM_UPDATE_WINDOW, 0, UPDATE_DMVMAP_WINDOW);
				}

				g_controlpanel->FlatDM();
				g_optcalc->UpdateDMMaxDeflection(g_AOSACAParams->DM_MAX_DEFLECTION);

				if (status && g_AOSACAParams->g_bPokeMatGeneration && k == g_AOSACAParams->DM_POKE_MAT_ITER)
				{			
					for (i=1;i<g_AOSACAParams->DM_POKE_MAT_ITER;i++)
					{
						VD_addV(m_dmTempInfMat[0], m_dmTempInfMat[0], m_dmTempInfMat[i], g_AOSACAParams->NUMACTS*CentSize);
						VD_addV(m_dmTempInfMat_Zernike[0], m_dmTempInfMat_Zernike[0], m_dmTempInfMat_Zernike[i], g_AOSACAParams->NUMACTS*MAX_TERM_NUMBER);  //for Zernike P_mat 10/20/2015
					}	

					if (parent->m_pProgressDlg && ::IsWindow(parent->m_pProgressDlg->GetSafeHwnd()))
						parent->m_pProgressDlg->PostMessage(WM_UPDATE_WINDOW, 0, UPDATE_PGB_WINDOW);
					VD_divC(m_dmTempInfMat[0], m_dmTempInfMat[0], g_AOSACAParams->NUMACTS*CentSize, g_AOSACAParams->DM_POKE_MAT_ITER);
					g_centroids->set_Pmat(m_dmTempInfMat[0]);

					VD_divC(m_dmTempInfMat_Zernike[0], m_dmTempInfMat_Zernike[0], g_AOSACAParams->NUMACTS*MAX_TERM_NUMBER, g_AOSACAParams->DM_POKE_MAT_ITER); //for Zernike P_mat by Jim 10/20/2015
					g_centroids->set_Pmat_Zernike(m_dmTempInfMat_Zernike[0]); //for Zernike P_mat by Jim 10/20/2015

					if (parent->m_pProgressDlg && ::IsWindow(parent->m_pProgressDlg->GetSafeHwnd()))
						parent->m_pProgressDlg->PostMessage(WM_UPDATE_WINDOW, 0, UPDATE_PGB_WINDOW);
					g_AOSACAParams->g_bNewPmat = true;
					g_AOSACAParams->g_bPokeMatGeneration = false;
					PlaySound(g_AOSACAParams->UtilsPath(_T("Balloon.wav")), NULL, SND_FILENAME);
					if (parent->m_pProgressDlg && ::IsWindow(parent->m_pProgressDlg->GetSafeHwnd()))
						parent->m_pProgressDlg->PostMessage(WM_UPDATE_WINDOW, 0, UPDATE_PGBD_WINDOW);
				}
				else if(!status && g_AOSACAParams->g_bPokeMatGeneration)
				{	
					g_AOSACAParams->g_stAppErrBuff.Empty();
					g_AOSACAParams->g_stAppErrBuff = "Error Occured while generating Poke Matrix!!!";
					g_AOSACAParams->ShowError(MB_ICONERROR);
					if (parent->m_pProgressDlg && ::IsWindow(parent->m_pProgressDlg->GetSafeHwnd()))
						parent->m_pProgressDlg->PostMessage(WM_UPDATE_WINDOW, 0, UPDATE_PGBC_WINDOW);
				}
				for (i=0;i<g_AOSACAParams->DM_POKE_MAT_ITER;i++)
				{
					delete [] m_dmTempInfMat[i];
					delete [] m_dmTempInfMat_Zernike[i];
				}
				delete [] m_dmTempInfMat;
				delete [] m_dvTempPhi1;
				delete [] m_dvTempPhi2;
				delete [] m_dmTempInfMat_Zernike;
				delete [] m_dvTempWaveZ1;
				delete [] m_dvTempWaveZ2; 
			}
			break;
		case WAIT_OBJECT_0+1: // Closed loop 				
			QueryPerformanceCounter(&time1);
			if(parent->InfMatrixSteps() && g_AOSACAParams->g_bCloseLoopThread)
			{
				QueryPerformanceCounter(&tCentroids);
				timing.loopClosed = g_AOSACAParams->g_bControlON;
				timing.frameWait = TicksToMs(parent->m_tFrameReady.QuadPart - time1.QuadPart);
				timing.frameAge = TicksToMs(parent->m_tFrameReady.QuadPart - parent->m_tFrameTrigger.QuadPart);
				timing.stale = (g_AOSACAParams->g_bControlON && tLastDM.QuadPart != 0) ?
					(parent->m_tFrameTrigger.QuadPart < tLastDM.QuadPart ? 1 : 0) : -1;
				timing.camTrigger = TicksToMs(parent->m_tFrameTriggered.QuadPart - parent->m_tFrameTrigger.QuadPart);
				timing.camExposure = TicksToMs(parent->m_tFrameBuffer.QuadPart - parent->m_tFrameTriggered.QuadPart);
				timing.camCopy = TicksToMs(parent->m_tFrameDone.QuadPart - parent->m_tFrameBuffer.QuadPart);
				timing.centroids = TicksToMs(tCentroids.QuadPart - parent->m_tFrameReady.QuadPart);

				if ((cent_unmatch > g_AOSACAParams->CYCLES_BELOW_SETCENTROIDNO && g_AOSACAParams->g_bControlON) || g_AOSACAParams->g_bResetMirror)
					(parent->m_pParent)->Initialize_CLoop();
				cent_unmatch = -1;

				//(parent->m_pParent)->Opt_Perform(); // step 5  //this code should run first before calculating voltage for Zernike control
				if (g_AOSACAParams->g_bControlON)
				{
					g_optcalc->Compute_Voltages();
					g_optcalc->Send_Voltages(COMP_BIT);
					QueryPerformanceCounter(&tDM);
					tLastDM = tDM;
					::WaitForSingleObject(WaitEvent, waitTimeCL);
					QueryPerformanceCounter(&tSettle);
					// Update the wavefront correction image
					g_AOSACAParams->g_bUpdateDMVMap = true;
				}
				else
				{
					tLastDM.QuadPart = 0;
					QueryPerformanceCounter(&tDM);
					tSettle = tDM;
				}
				SetEvent(g_AOSACAParams->g_ehCamSnap);
				// Updating the WFS image(incl.Centroids), wave map, psf, slope vectors and DM map
				// computes the analysis and requests a display update, never waits for the GUI
				(parent->m_pParent)->Opt_Perform(); // step 5
				g_wflogger->AddFrame();		// only queues the data, returns at once if not logging
				QueryPerformanceCounter(&tOpt);
				// Update Frequency
				QueryPerformanceCounter(&time2);
				double dt = double(time2.QuadPart - time1.QuadPart);
				elapsedTimes[elapsedIndex] = dt;
				elapsedIndex = (elapsedIndex + 1) % 10;
				if (elapsedIndex == 0) bufferFull = true;

				// Compute average over filled slots
				int count = bufferFull ? 10 : elapsedIndex;
				double avgDt = 0.0;
				for (int i = 0; i < count; ++i)
					avgDt += elapsedTimes[i];
				avgDt /= count;

				// Convert to frequency
				// shown by the GUI thread with the next display update
				(parent->m_pParent)->m_dLoopFreq = double(g_AOSACAParams->m_lnFreq) / avgDt;

				QueryPerformanceCounter(&tEnd);
				timing.dm = TicksToMs(tDM.QuadPart - tCentroids.QuadPart);
				timing.settle = TicksToMs(tSettle.QuadPart - tDM.QuadPart);
				timing.optPerform = TicksToMs(tOpt.QuadPart - tSettle.QuadPart);
				timing.gui = TicksToMs(tEnd.QuadPart - tOpt.QuadPart);
				timing.total = TicksToMs(tEnd.QuadPart - time1.QuadPart);
				parent->AddLoopTiming(timing);
			}
			else if (g_AOSACAParams->g_bControlON)
			{
				++cent_unmatch;
				SetEvent(g_AOSACAParams->g_ehCamSnap);
				// Updating the wave map, psf and slope vectors
				(parent->m_pParent)->Opt_Perform(); // step 5
			}
			break;
		case WAIT_OBJECT_0+2: // Terminate Thread			
			bRunThread = false;
			SetEvent(parent->m_ehThreadExit);
			break;
		default:
			break;
		}
	}while(bRunThread);

	return 0;
}
