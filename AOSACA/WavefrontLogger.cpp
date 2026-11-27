// WavefrontLogger.cpp: logs Zernike coefficients of the WFS measurement to a CSV file
//////////////////////////////////////////////////////////////////////

#include "stdafx.h"
#include "AOSACA.h"
#include "WavefrontLogger.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

extern AOSACAParams	*g_AOSACAParams;
extern CCentroid	*g_centroids;
extern COptCalc		*g_optcalc;

CWavefrontLogger::CWavefrontLogger()
{
	InitializeCriticalSection(&m_cs);
	m_ehData = CreateEvent(NULL, FALSE, FALSE, NULL);
	m_ehStop = CreateEvent(NULL, FALSE, FALSE, NULL);
	m_hThread = NULL;
	m_fp = NULL;
	m_bAccept = 0;
	m_nFrames = 0;
	m_nAverage = 0;
	m_nQueued = 0;
	m_hNotify = NULL;
}

CWavefrontLogger::~CWavefrontLogger()
{
	Stop();
	CloseHandle(m_ehData);
	CloseHandle(m_ehStop);
	DeleteCriticalSection(&m_cs);
}

bool CWavefrontLogger::Start(int nAverage, HWND hNotify)
{
	if (m_hThread != NULL)
		return false;

	// measurements\WF_<date>_<time>.csv in the application folder
	CString folder = g_AOSACAParams->g_stAppHomePath + _T("measurements\\");
	CreateDirectory(folder, NULL);
	SYSTEMTIME st;
	GetLocalTime(&st);
	m_strFileName.Format(_T("%sWF_%s%04d-%02d-%02d_%02d-%02d-%02d.csv"), (LPCTSTR)folder,
		nAverage > 0 ? _T("single_") : _T(""), st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);

	_tfopen_s(&m_fp, m_strFileName, _T("w"));
	if (m_fp == NULL)
	{
		g_AOSACAParams->g_stAppErrBuff.Format(_T("Cannot open %s for writing. Check folder permissions!"), (LPCTSTR)m_strFileName);
		g_AOSACAParams->ShowError(MB_ICONERROR);
		return false;
	}

	m_nAverage = nAverage;
	m_nQueued = 0;
	m_nFrames = 0;
	m_hNotify = hNotify;
	m_strHeader = BuildHeader();
	EnterCriticalSection(&m_cs);
	m_queue.clear();
	LeaveCriticalSection(&m_cs);
	ResetEvent(m_ehData);
	ResetEvent(m_ehStop);
	QueryPerformanceCounter(&m_tStart);

	m_hThread = CreateThread(NULL, 0, WriterThread, this, 0, NULL);
	SetThreadPriority(m_hThread, THREAD_PRIORITY_BELOW_NORMAL);
	InterlockedExchange(&m_bAccept, 1);
	return true;
}

void CWavefrontLogger::Stop()
{
	if (m_hThread == NULL)
		return;
	InterlockedExchange(&m_bAccept, 0);
	SetEvent(m_ehStop);
	::WaitForSingleObject(m_hThread, 5000);
	CloseHandle(m_hThread);
	m_hThread = NULL;
}

void CWavefrontLogger::AddFrame()
{
	if (!m_bAccept)
		return;

	WFLogRecord rec;
	LARGE_INTEGER now;
	QueryPerformanceCounter(&now);
	rec.time_ms = double(now.QuadPart - m_tStart.QuadPart) * 1000. / double(g_AOSACAParams->m_lnFreq);
	rec.loopClosed = g_AOSACAParams->g_bControlON;
	rec.spotsFound = g_centroids->GetCentroidCount();
	rec.rms = g_optcalc->retn_RMS();
	g_optcalc->get_ZCoeffs_all(rec.z, MAX_TERM_NUMBER);

	EnterCriticalSection(&m_cs);
	m_queue.push_back(rec);
	LeaveCriticalSection(&m_cs);
	SetEvent(m_ehData);

	// single measurement: take exactly m_nAverage frames
	if (m_nAverage > 0 && ++m_nQueued >= m_nAverage)
		InterlockedExchange(&m_bAccept, 0);
}

DWORD WINAPI CWavefrontLogger::WriterThread(LPVOID pParam)
{
	CWavefrontLogger *parent = (CWavefrontLogger *)pParam;
	bool single = parent->m_nAverage > 0;
	FILE *fp = parent->m_fp;
	WFLogRecord sum;
	memset(&sum, 0, sizeof(sum));
	long collected = 0;

	if (!single)
		fputs(parent->m_strHeader, fp);

	HANDLE hEvents[2] = { parent->m_ehStop, parent->m_ehData };
	bool bRun = true;
	while (bRun)
	{
		if (::WaitForMultipleObjects(2, hEvents, FALSE, INFINITE) == WAIT_OBJECT_0)
			bRun = false;	// write what is still queued, then quit

		std::deque<WFLogRecord> batch;
		EnterCriticalSection(&parent->m_cs);
		batch.swap(parent->m_queue);
		LeaveCriticalSection(&parent->m_cs);

		for (size_t i = 0; i < batch.size(); i++)
		{
			const WFLogRecord &rec = batch[i];
			if (single)
			{
				if (collected >= parent->m_nAverage)
					break;
				sum.time_ms += rec.time_ms;
				sum.loopClosed = sum.loopClosed || rec.loopClosed;
				if (collected == 0 || rec.spotsFound < sum.spotsFound)
					sum.spotsFound = rec.spotsFound;
				sum.rms += rec.rms;
				for (int k = 0; k < MAX_TERM_NUMBER; k++)
					sum.z[k] += rec.z[k];
				collected++;
			}
			else
			{
				parent->WriteRow(fp, rec, parent->m_nFrames);
				collected++;
			}
			InterlockedExchange(&parent->m_nFrames, collected);
		}

		if (single && collected >= parent->m_nAverage)
			bRun = false;
		else if (!single)
			fflush(fp);
	}

	if (single)
	{
		CStringA text;
		fputs(parent->m_strHeader, fp);
		if (collected > 0)
		{
			sum.time_ms /= collected;
			sum.rms /= collected;
			for (int k = 0; k < MAX_TERM_NUMBER; k++)
				sum.z[k] /= collected;
			parent->WriteRow(fp, sum, 0);
		}
		if (collected < parent->m_nAverage)
		{
			text.Format("# measurement stopped after %ld of %d frames\n", collected, parent->m_nAverage);
			fputs(text, fp);
		}
	}
	fclose(fp);
	parent->m_fp = NULL;

	if (single && parent->m_hNotify)
		::PostMessage(parent->m_hNotify, WM_WFLOG_DONE, 0, 0);
	return 0;
}

void CWavefrontLogger::WriteRow(FILE *fp, const WFLogRecord &rec, long frame)
{
	fprintf(fp, "%.3f,%ld,%d,%d,%.6f", rec.time_ms, frame, rec.loopClosed ? 1 : 0, rec.spotsFound, rec.rms);
	for (int k = 0; k < MAX_TERM_NUMBER; k++)
		fprintf(fp, ",%.6f", rec.z[k]);
	fputs("\n", fp);
}

CStringA CWavefrontLogger::BuildHeader()
{
	CStringA header, line;
	SYSTEMTIME st;
	GetLocalTime(&st);

	header = "# AOSACA wavefront measurement\n";
	line.Format("# date = %04d-%02d-%02d %02d:%02d:%02d\n", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
	header += line;
	if (m_nAverage > 0)
		line.Format("# mode = single measurement, average of %d frames (time_ms, rms_um and Z are averaged, spots_found is the minimum)\n", m_nAverage);
	else
		line = "# mode = continuous, one row per processed frame\n";
	header += line;
	line.Format("# setup = %S\n", (LPCTSTR)g_AOSACAParams->SETUP_TYPE);
	header += line;

	header += "#\n# --- wavefront sensor ---\n";
	line.Format("# camera_pixel_pitch_um = %.4f (effective, incl. binning)\n", g_AOSACAParams->MICRONS_PER_PIXEL);
	header += line;
	line.Format("# mla_pitch_um = %.4f\n", g_AOSACAParams->LENSLET_DIAMETER_MICRONS);
	header += line;
	line.Format("# mla_focal_length_um = %.4f\n", g_AOSACAParams->LENSLET_FOCAL_LENGTH_MICRONS);
	header += line;
	line.Format("# magnification = %.4f (pupil to WFS)\n", g_AOSACAParams->MAGNIFICATION);
	header += line;
	line.Format("# image_size_px = %d x %d\n", g_AOSACAParams->IMAGE_WIDTH_PIX, g_AOSACAParams->IMAGE_HEIGHT_PIX);
	header += line;
	line.Format("# exposure_ms = %d\n# gain_db = %d\n", g_AOSACAParams->EXPOSURE_MS, g_AOSACAParams->CAMGAIN_DB);
	header += line;

	header += "#\n# --- measurement ---\n";
	line.Format("# wavelength_um = %.4f\n", g_AOSACAParams->WAVELENGTH_MICRONS);
	header += line;
	line.Format("# zernike_fit_pupil_diameter_um = %.1f\n", g_AOSACAParams->PUPIL_FIT_SIZE_MICRONS);
	header += line;
	line.Format("# control_pupil_diameter_mm = %.2f\n", g_centroids->pupil_usedforcorrection);
	header += line;
	line.Format("# pupil_center_px = %.2f, %.2f\n", g_AOSACAParams->PUPIL_CENTER.x, g_AOSACAParams->PUPIL_CENTER.y);
	header += line;
	line.Format("# lenslets_in_pupil = %d\n", g_centroids->get_TotalCentCount());
	header += line;

	header += "#\n# --- zernike convention ---\n";
	header += "# OSA/ANSI single index j, RMS normalized, coefficients in um, piston (j = 0) not fitted\n";
	header += "# x/y orientation as on the WFS camera image (not verified against the pupil orientation)\n";
	header += "# rms_um = RMS shown in the GUI (zonal reconstruction, tip/tilt removed, relative to the target wavefront)\n";
	header += "# j: n m\n";
	for (int j = 1; j <= MAX_TERM_NUMBER; j++)
	{
		int n = (int)ceil((-3. + sqrt(9. + 8. * j)) / 2.);
		int m = 2 * j - n * (n + 2);
		line.Format("# Z%d: %d %d\n", j, n, m);
		header += line;
	}

	header += "time_ms,frame,loop_closed,spots_found,rms_um";
	for (int j = 1; j <= MAX_TERM_NUMBER; j++)
	{
		line.Format(",Z%d", j);
		header += line;
	}
	header += "\n";
	return header;
}
