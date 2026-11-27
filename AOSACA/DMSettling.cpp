// DMSettling.cpp: measurement of the DM settling time with the WFS
//////////////////////////////////////////////////////////////////////

#include "stdafx.h"
#include "AOSACA.h"
#include "DMSettling.h"
#include <vector>

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

extern AOSACAParams	*g_AOSACAParams;
extern CCentroid	*g_centroids;
extern COptCalc		*g_optcalc;

static const double SETTLE_DELAYS_MS[] = { 0., 0.5, 1., 1.5, 2., 3., 4., 5., 6., 8., 10., 15., 20., 30., 50. };
static const int	SETTLE_REPEATS = 4;
static const double	SETTLED_WAIT_MS = 200.;	// assumed to be fully settled
static const int	REFERENCE_FRAMES = 3;
static const double	SETTLED_LIMIT = 0.05;	// remaining movement counted as settled (5 %)

// Takes one snapshot and finds the centroids
static bool CaptureCentroids(std::vector<double> &cent, std::vector<unsigned char> &found)
{
	ResetEvent(g_AOSACAParams->g_ehCamNewFrame);
	SetEvent(g_AOSACAParams->g_ehCamSnap);
	if (::WaitForSingleObject(g_AOSACAParams->g_ehCamNewFrame, 1000) != WAIT_OBJECT_0)
		return false;
	memcpy(g_AOSACAParams->g_pLocalImgBuff, g_AOSACAParams->g_pImgBuffPrc,
		g_AOSACAParams->IMAGE_WIDTH_PIX * g_AOSACAParams->IMAGE_HEIGHT_PIX);
	g_centroids->LocateAllCentroid(g_AOSACAParams->g_pLocalImgBuff);

	short n = g_centroids->get_TotalCentCount();
	short geo;
	const double *c = g_centroids->get_Centroids(geo);
	const bool *f = g_centroids->get_CentFound();
	cent.assign(c, c + 2 * n);
	found.assign(f, f + n);
	return true;
}

// Mean centroids of several frames, a spot counts as found if found in all frames
static bool CaptureReference(std::vector<double> &cent, std::vector<unsigned char> &found)
{
	std::vector<double> c;
	std::vector<unsigned char> f;
	for (int k = 0; k < REFERENCE_FRAMES; k++)
	{
		if (!CaptureCentroids(c, f))
			return false;
		if (k == 0)
		{
			cent.assign(c.size(), 0.);
			found.assign(f.size(), 1);
		}
		for (size_t i = 0; i < c.size(); i++)
			cent[i] += c[i] / REFERENCE_FRAMES;
		for (size_t i = 0; i < f.size(); i++)
			found[i] = found[i] && f[i];
	}
	return true;
}

// Part of the step from 'from' to 'to' that is still missing in 'cent' (1 = not moved, 0 = arrived),
// projected on the step direction, using only spots found in all three
static double RemainingFraction(const std::vector<double> &cent, const std::vector<unsigned char> &found,
	const std::vector<double> &from, const std::vector<double> &to, const std::vector<unsigned char> &refFound)
{
	size_t n = found.size();
	double num = 0., den = 0.;
	for (size_t i = 0; i < n; i++)
	{
		if (!found[i] || !refFound[i])
			continue;
		for (size_t xy = 0; xy < 2; xy++)
		{
			size_t k = i + xy * n;
			double step = to[k] - from[k];
			num += (to[k] - cent[k]) * step;
			den += step * step;
		}
	}
	return den > 0. ? num / den : 0.;
}

bool MeasureDMSettling(CString &summary)
{
	const int nAct = g_AOSACAParams->NUMACTS;
	const int nDelays = sizeof(SETTLE_DELAYS_MS) / sizeof(SETTLE_DELAYS_MS[0]);
	const double amplitude = g_AOSACAParams->DM_POKE_MAT_MAX_DEF;

	// State A: current DM shape, state B: A plus a defocus-like pattern (peak = amplitude)
	std::vector<double> dmA(g_AOSACAParams->g_DMDeflections, g_AOSACAParams->g_DMDeflections + nAct);
	std::vector<double> pattern;
	const int grid = g_AOSACAParams->DMGRID;
	for (int row = 0; row < grid; row++)
		for (int col = 0; col < grid; col++)
			if (g_AOSACAParams->g_bActuatorMask[row * grid + col])
			{
				double x = col - (grid - 1) / 2., y = row - (grid - 1) / 2.;
				pattern.push_back(x * x + y * y);
			}
	if ((int)pattern.size() != nAct)
	{
		summary.Format(_T("Actuator mask has %d actuators, expected %d."), (int)pattern.size(), nAct);
		return false;
	}
	double mean = 0., peak = 0.;
	for (int a = 0; a < nAct; a++)
		mean += pattern[a] / nAct;
	for (int a = 0; a < nAct; a++)
	{
		pattern[a] -= mean;
		peak = max(peak, fabs(pattern[a]));
	}
	std::vector<double> dmB(nAct);
	for (int a = 0; a < nAct; a++)
		dmB[a] = min(1., max(-1., dmA[a] + amplitude * pattern[a] / peak));

	// Settled reference positions of both states
	std::vector<double> centA, centB, cent;
	std::vector<unsigned char> foundA, foundB, found, refFound;
	g_optcalc->SendVoltsTest(dmA.data());
	g_AOSACAParams->PreciseWaitMs(SETTLED_WAIT_MS);
	bool ok = CaptureReference(centA, foundA);
	g_optcalc->SendVoltsTest(dmB.data());
	g_AOSACAParams->PreciseWaitMs(SETTLED_WAIT_MS);
	ok = ok && CaptureReference(centB, foundB);
	if (!ok)
	{
		g_optcalc->SendVoltsTest(dmA.data());
		summary = _T("No camera frame received.");
		return false;
	}

	int nA = 0, nRef = 0;
	double stepRms = 0.;
	refFound.resize(foundA.size());
	for (size_t i = 0; i < foundA.size(); i++)
	{
		nA += foundA[i];
		refFound[i] = foundA[i] && foundB[i];
		if (refFound[i])
		{
			nRef++;
			double dx = centB[i] - centA[i], dy = centB[i + foundA.size()] - centA[i + foundA.size()];
			stepRms += dx * dx + dy * dy;
		}
	}
	stepRms = nRef > 0 ? sqrt(stepRms / nRef) : 0.;
	if (nRef < 0.9 * nA)
	{
		g_optcalc->SendVoltsTest(dmA.data());
		summary.Format(_T("Too many spots lost in the stepped DM shape (%d of %d found). Reduce DM_POKE_MAT_MAX_DEF."), nRef, nA);
		return false;
	}

	// Noise of the remaining fraction from repeated frames of the settled state B
	double noise = 0.;
	for (int k = 0; k < REFERENCE_FRAMES; k++)
	{
		CaptureCentroids(cent, found);
		double f = RemainingFraction(cent, found, centA, centB, refFound);
		noise += f * f / REFERENCE_FRAMES;
	}
	noise = sqrt(noise);

	// Steps A -> B and B -> A, frame taken 'delay' after the DM command
	std::vector<double> remaining[2];	// [direction][delay * SETTLE_REPEATS + repeat]
	std::vector<double> actualDelay[2];
	for (int d = 0; d < nDelays && ok; d++)
	{
		for (int r = 0; r < SETTLE_REPEATS && ok; r++)
		{
			for (int dir = 0; dir < 2 && ok; dir++)
			{
				const std::vector<double> &from = dir == 0 ? dmA : dmB;
				const std::vector<double> &to = dir == 0 ? dmB : dmA;
				g_optcalc->SendVoltsTest(const_cast<double*>(from.data()));
				g_AOSACAParams->PreciseWaitMs(SETTLED_WAIT_MS);

				LARGE_INTEGER tSent, tSnap;
				g_optcalc->SendVoltsTest(const_cast<double*>(to.data()));
				QueryPerformanceCounter(&tSent);
				g_AOSACAParams->PreciseWaitMs(SETTLE_DELAYS_MS[d]);
				QueryPerformanceCounter(&tSnap);
				ok = CaptureCentroids(cent, found);

				remaining[dir].push_back(dir == 0 ? RemainingFraction(cent, found, centA, centB, refFound)
					: RemainingFraction(cent, found, centB, centA, refFound));
				actualDelay[dir].push_back(double(tSnap.QuadPart - tSent.QuadPart) * 1000. / double(g_AOSACAParams->m_lnFreq));
			}
		}
	}
	g_optcalc->SendVoltsTest(dmA.data());	// restore the DM shape
	if (!ok)
	{
		summary = _T("No camera frame received.");
		return false;
	}

	// File
	CString folder = g_AOSACAParams->g_stAppHomePath + _T("measurements\\");
	CreateDirectory(folder, NULL);
	SYSTEMTIME st;
	GetLocalTime(&st);
	CString filename;
	filename.Format(_T("%sdm_settling_%04d-%02d-%02d_%02d-%02d-%02d.csv"), (LPCTSTR)folder,
		st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
	FILE *fp = NULL;
	_tfopen_s(&fp, filename, _T("w"));
	if (fp)
	{
		fprintf(fp, "# AOSACA DM settling measurement\n");
		fprintf(fp, "# step between current DM shape and current shape + defocus-like pattern, peak %.3f (normalized)\n", amplitude);
		fprintf(fp, "# exposure_ms = %d, exposure starts ~0.6 ms after delay (software trigger)\n", g_AOSACAParams->EXPOSURE_MS);
		fprintf(fp, "# spots_used = %d, step_rms_px = %.3f, noise_of_remaining = %.4f\n", nRef, stepRms, noise);
		fprintf(fp, "# remaining = part of the spot movement still missing (1 = not moved, 0 = settled, < 0 = overshoot)\n");
		fprintf(fp, "# direction 0: current shape -> stepped shape, 1: back\n");
		fprintf(fp, "delay_ms,repeat,direction,actual_delay_ms,remaining\n");
		for (int d = 0; d < nDelays; d++)
			for (int r = 0; r < SETTLE_REPEATS; r++)
				for (int dir = 0; dir < 2; dir++)
				{
					int k = d * SETTLE_REPEATS + r;
					fprintf(fp, "%.1f,%d,%d,%.3f,%.4f\n", SETTLE_DELAYS_MS[d], r, dir, actualDelay[dir][k], remaining[dir][k]);
				}
		fclose(fp);
	}

	// Summary: mean remaining per delay, settled = first delay from which on both directions stay below the limit
	CString line;
	summary.Format(_T("Spot movement still missing after the DM step\n(step %.2f px rms, %d spots, noise %.1f %%)\n\ndelay [ms]\tforward\tback\n"),
		stepRms, nRef, 100. * noise);
	double settledDelay = -1.;
	for (int d = nDelays - 1; d >= 0; d--)
	{
		bool settled = true;
		for (int dir = 0; dir < 2; dir++)
			for (int r = 0; r < SETTLE_REPEATS; r++)
				settled = settled && fabs(remaining[dir][d * SETTLE_REPEATS + r]) < SETTLED_LIMIT;
		if (!settled)
			break;
		settledDelay = SETTLE_DELAYS_MS[d];
	}
	for (int d = 0; d < nDelays; d++)
	{
		double m[2] = { 0., 0. };
		for (int dir = 0; dir < 2; dir++)
			for (int r = 0; r < SETTLE_REPEATS; r++)
				m[dir] += remaining[dir][d * SETTLE_REPEATS + r] / SETTLE_REPEATS;
		line.Format(_T("%.1f\t\t%.1f %%\t%.1f %%\n"), SETTLE_DELAYS_MS[d], 100. * m[0], 100. * m[1]);
		summary += line;
	}
	if (settledDelay >= 0.)
		line.Format(_T("\nSettled (< %.0f %% in all repeats) from %.1f ms on. Current DM_SETTLE_MS = %.1f ms.\n"),
			100. * SETTLED_LIMIT, settledDelay, g_AOSACAParams->DM_SETTLE_MS);
	else
		line.Format(_T("\nNot settled within %.0f ms.\n"), SETTLE_DELAYS_MS[nDelays - 1]);
	summary += line;
	summary += _T("\nSaved: ") + filename;
	return true;
}
