// WFSImageDlg.cpp : implementation file
//

#include "stdafx.h"
#include "AOSACA.h"
#include "WFSImageDlg.h"
#include "afxdialogex.h"

//Optivec library headers
#include "VecALL.h"
#include "MatALL.h"

extern AOSACAParams	*g_AOSACAParams;
extern CCentroid	*g_centroids;
extern CCamera_IDS	*g_camera;

// CWFSImageDlg dialog

IMPLEMENT_DYNAMIC(CWFSImageDlg, CDialogEx)


CWFSImageDlg::CWFSImageDlg(CWnd* pParent /*=NULL*/) 
	: CDialogEx(CWFSImageDlg::IDD, pParent)
{
	m_pParent=(CAOSACADlg *)pParent;
	m_ubData	= NULL;
	bmi = NULL;
	m_hMemDC = NULL;
	m_hMemBmp = NULL;
	m_hOldMemBmp = NULL;
	m_pViewBits = NULL;
	m_dZoom = 1.;
	m_dViewX = m_dViewY = 0.;
	m_bPanning = m_bDragged = false;
	m_bLastDrawCentroids = m_bLastDrawSearchBoxes = false;
	imagedisp = NULL;
	m_bDrawSearchBoxes = false;
	m_bDrawCentroids = false;
	m_bShowROIs = false;
	m_bUseLoopFrame = false;
	m_bLoopDrawCentroids = false;
	m_sLoopGeoInd = -1;
	m_pShownImage = NULL;
}

void CWFSImageDlg::SetLoopFrame(const BYTE *img, bool drawCentroids)
{
	memcpy(m_ubData, img, DIBSecWidth * DIBSecHeight);
	short n = g_centroids->get_TotalCentCount();
	const double *cent = g_centroids->get_Centroids(m_sLoopGeoInd);
	const bool *found = g_centroids->get_CentFound();
	const bool *use = g_centroids->get_UseCentroids();
	m_vLoopCentroids.assign(cent, cent + 2 * n);
	m_vLoopFound.assign(found, found + n);
	m_vLoopUse.assign(use, use + n);
	m_bLoopDrawCentroids = drawCentroids;
}

CWFSImageDlg::~CWFSImageDlg()
{
}

void CWFSImageDlg::DoDataExchange(CDataExchange* pDX)
{
	CDialogEx::DoDataExchange(pDX);
	DDX_Control(pDX, IDH_WFSIMAGE, m_WFImageDisp);
	//DDX_Control(pDX, IDL_CMAPBARG, m_CMapBargray);
	//DDX_Control(pDX, IDL_CMAPBARS, m_CMapBarsummer);
}


BEGIN_MESSAGE_MAP(CWFSImageDlg, CDialogEx)
	ON_MESSAGE(WM_UPDATE_WINDOW, OnUpdateWindow)
	ON_WM_CLOSE()
	ON_WM_ERASEBKGND()
	ON_WM_MOUSEMOVE()
	ON_WM_LBUTTONUP()
	ON_WM_LBUTTONDOWN()
	ON_WM_RBUTTONUP()
	ON_WM_MOUSEWHEEL()
	ON_WM_PAINT()
END_MESSAGE_MAP()


// CWFSImageDlg message handlers

void CWFSImageDlg::OnClose()
{
	// TODO: Add your message handler code here and/or call default
	delete m_gdiPenRed;
	delete m_gdiPenWhite;
	if (m_ubData) delete [] m_ubData;
	delete bmi;
	delete imagedisp;
	imagedisp = NULL;
	delete matrix;
	if (m_hMemDC)
	{
		SelectObject(m_hMemDC, m_hOldMemBmp);
		DeleteObject(m_hMemBmp);
		DeleteDC(m_hMemDC);
		m_hMemDC = NULL;
	}

	CDialogEx::OnClose();
}

BOOL CWFSImageDlg::OnEraseBkgnd(CDC* pDC)
{
	// TODO: Add your message handler code here and/or call default
	CRect rect;
    GetClientRect(&rect);
    CBrush *pOld = pDC->SelectObject(&g_AOSACAParams->m_bkgndbrush);
    BOOL bRes  = pDC->PatBlt(0, 0, rect.Width(), rect.Height(), PATCOPY);
    pDC->SelectObject(pOld);    // restore old brush
    return bRes;
//	return CDialogEx::OnEraseBkgnd(pDC);
}


BOOL CWFSImageDlg::OnInitDialog()
{
	CDialogEx::OnInitDialog();
	// TODO:  Add extra initialization here
	CFont *fnt1;
	fnt1 = new CFont();
	fnt1->CreateFont(20,8,0,0,600,0,1,0,0,0,0,0,0,_T("Arial"));
	// create pens	
	m_gdiPenRed = new Pen(Color(255, 0, 0), 1);
	m_gdiPenWhite = new Pen(Color(255, 255, 255), 1);

	DIBSecWidth = g_AOSACAParams->IMAGE_WIDTH_PIX;
	DIBSecHeight = g_AOSACAParams->IMAGE_HEIGHT_PIX;
	BitsPerPixel = 8;	
	m_ubData = new unsigned char [g_AOSACAParams->IMAGE_WIDTH_PIX*g_AOSACAParams->IMAGE_HEIGHT_PIX];
	ZeroMemory(m_ubData, g_AOSACAParams->IMAGE_WIDTH_PIX*g_AOSACAParams->IMAGE_HEIGHT_PIX);
	
	Stride = ((DIBSecWidth * BitsPerPixel + 31L) & (~31L)) / 8L;

	m_BUpdate = false;

	return TRUE;  // return TRUE unless you set the focus to a control
	// EXCEPTION: OCX Property Pages should return FALSE
}

// point: in the image display (screen pixels)
bool CWFSImageDlg::InImage(CPoint point) const
{
	return point.x >= 0 && point.x < DIBSecWidth && point.y >= 0 && point.y < DIBSecHeight;
}

// camera pixel under a point of the image display
CDPoint CWFSImageDlg::ToImagePixel(CPoint point) const
{
	CDPoint pt;
	pt.x = floor(m_dViewX + point.x / m_dZoom);
	pt.y = floor(m_dViewY + point.y / m_dZoom);
	return pt;
}

// camera position under a point of the image display, in pixel indices (pixel i has its centre at i),
// to 0.01 px: when zoomed, a click can place the pupil center between pixels
CDPoint CWFSImageDlg::ToImagePosition(CPoint point) const
{
	CDPoint pt;
	pt.x = floor((m_dViewX + (point.x + 0.5) / m_dZoom - 0.5) * 100. + 0.5) / 100.;
	pt.y = floor((m_dViewY + (point.y + 0.5) / m_dZoom - 0.5) * 100. + 0.5) / 100.;
	return pt;
}

// Click: zoom to the ROI under the cursor (or a mouse mode action like selecting the pupil center).
// Drag while zoomed: move the image.
void CWFSImageDlg::OnLButtonDown(UINT nFlags, CPoint point)
{
	point.Offset(-m_slx, -m_sly);
	if (m_dZoom > 1. && InImage(point))
	{
		m_bPanning = true;
		m_bDragged = false;
		m_ptDragStart = point;
		m_dDragViewX = m_dViewX;
		m_dDragViewY = m_dViewY;
		SetCapture();
	}
}

void CWFSImageDlg::OnLButtonUp(UINT nFlags, CPoint point)
{
	point.Offset(-m_slx, -m_sly);
	bool dragged = m_bPanning && m_bDragged;
	if (m_bPanning)
	{
		m_bPanning = false;
		ReleaseCapture();
	}
	if (dragged || !InImage(point))
		return;
	if (m_pParent->ObtainMouseMode() == MOUSE_NORMAL)
		ZoomToROI(ToImagePixel(point));
	else
		m_pParent->lBtnUp_ImageDlg(ToImagePosition(point));
}

// right click: back to the full image
void CWFSImageDlg::OnRButtonUp(UINT nFlags, CPoint point)
{
	if (m_dZoom > 1.)
		SetView(1., 0., 0.);
}

// Ctrl + wheel: zoom around the cursor
BOOL CWFSImageDlg::OnMouseWheel(UINT nFlags, short zDelta, CPoint pt)
{
	CPoint point = pt;
	ScreenToClient(&point);
	point.Offset(-m_slx, -m_sly);
	if (!(nFlags & MK_CONTROL) || !InImage(point))
		return CDialogEx::OnMouseWheel(nFlags, zDelta, pt);
	double zoom = max(1., min(m_dZoom * pow(1.25, zDelta / 120.), WFS_ZOOM_MAX));
	// the image coordinate under the cursor stays under the cursor
	double x = m_dViewX + point.x / m_dZoom, y = m_dViewY + point.y / m_dZoom;
	SetView(zoom, x - point.x / zoom, y - point.y / zoom);
	return TRUE;
}

void CWFSImageDlg::OnMouseMove(UINT nFlags, CPoint point)
{
	point.Offset(-m_slx, -m_sly);
	if (m_bPanning)
	{
		CPoint d = point - m_ptDragStart;
		if (abs(d.x) + abs(d.y) > 2)
			m_bDragged = true;
		if (m_bDragged)
			SetView(m_dZoom, m_dDragViewX - d.x / m_dZoom, m_dDragViewY - d.y / m_dZoom);
		return;
	}
	if (InImage(point))
		m_pParent->mouseMove_ImageDlg(ToImagePosition(point));
}

// zoom (clamped to 1..WFS_ZOOM_MAX) and image coordinate of the top left corner (clamped to the image)
void CWFSImageDlg::SetView(double zoom, double viewX, double viewY)
{
	m_dZoom = max(1., min(zoom, WFS_ZOOM_MAX));
	m_dViewX = max(0., min(viewX, DIBSecWidth - DIBSecWidth / m_dZoom));
	m_dViewY = max(0., min(viewY, DIBSecHeight - DIBSecHeight / m_dZoom));
	Redraw();
}

// show the ROI that contains the camera pixel, with a margin of 2 pixels
void CWFSImageDlg::ZoomToROI(CDPoint pixel)
{
	if (!g_centroids->IsSearchArrayReady())
		return;
	const int size = g_AOSACAParams->SEARCHBOX_SIZE;
	short n = g_centroids->get_TotalCentCount();
	std::vector<double> ref(2 * n);
	g_centroids->get_RefPoints(ref.data());
	const bool *use = g_centroids->get_UseCentroids();
	for (int i = 0; i < n; i++)
	{
		int x0 = (int)floor(ref[i] - size / 2. + 0.5), y0 = (int)floor(ref[i + n] - size / 2. + 0.5);
		if (use[i] && pixel.x >= x0 && pixel.x < x0 + size && pixel.y >= y0 && pixel.y < y0 + size)
		{
			double zoom = min(DIBSecWidth, DIBSecHeight) / (size + 4.);
			SetView(zoom, x0 + size / 2. - DIBSecWidth / zoom / 2., y0 + size / 2. - DIBSecHeight / zoom / 2.);
			return;
		}
	}
}

// Draws the last frame again with the new view. While live, in closed loop or generating the poke matrix
// the next frame does it (and the AO thread may be writing the loop frame copy).
void CWFSImageDlg::Redraw()
{
	if (g_AOSACAParams->g_last_click == LIVE || g_AOSACAParams->g_bCloseLoopThread || g_AOSACAParams->g_bPokeMatGeneration)
		return;
	m_BUpdate = true;
	m_bDrawCentroids = m_bLastDrawCentroids;
	m_bDrawSearchBoxes = m_bLastDrawSearchBoxes;
	OnPaint();
}

// outline of the centroiding ROI around a reference position (camera pixel indices), in screen pixels
CRect CWFSImageDlg::ROIRect(double refx, double refy) const
{
	const int size = g_AOSACAParams->SEARCHBOX_SIZE;
	int x0 = (int)floor(refx - size / 2. + 0.5), y0 = (int)floor(refy - size / 2. + 0.5);
	return CRect((int)floor(ToScreenX(x0) + 0.5), (int)floor(ToScreenY(y0) + 0.5),
		(int)floor(ToScreenX(x0 + size) + 0.5), (int)floor(ToScreenY(y0 + size) + 0.5));
}

void CWFSImageDlg::OnPaint()
{
	CPaintDC dc(this); // device context for painting
	if (!m_hMemDC)
		return;		// InitParam not called yet

	if (m_BUpdate)
	{
		// Select correct image buffer
		BYTE* pImg;
		if (m_bUseLoopFrame)
			pImg = m_ubData;
		else if (g_AOSACAParams->g_last_click == LIVE || g_AOSACAParams->g_last_click == SNAP)
			pImg = g_AOSACAParams->g_pImgBuffPrc;
		else
			pImg = g_AOSACAParams->g_pLocalImgBuff;
		m_pShownImage = pImg;
		m_bLastDrawCentroids = m_bDrawCentroids;
		m_bLastDrawSearchBoxes = m_bDrawSearchBoxes;

		// image: shown part, every screen pixel takes the camera pixel below it (zoomed pixels stay sharp)
		GdiFlush();		// GDI is done with the bitmap before writing its pixels
		std::vector<int> col(DIBSecWidth);
		for (int sx = 0; sx < DIBSecWidth; sx++)
			col[sx] = (std::min)((int)(m_dViewX + (sx + 0.5) / m_dZoom), (int)DIBSecWidth - 1);
		for (int sy = 0; sy < DIBSecHeight; sy++)
		{
			const BYTE *row = pImg + (std::min)((int)(m_dViewY + (sy + 0.5) / m_dZoom), (int)DIBSecHeight - 1) * DIBSecWidth;
			RGBQUAD *dst = m_pViewBits + sy * DIBSecWidth;
			for (int sx = 0; sx < DIBSecWidth; sx++)
				dst[sx] = bmi->bmiColors[row[col[sx]]];
		}

		// draw histogram (masked to pupil)
		const int HIST_SIZE = 256;
		int histogram[HIST_SIZE] = { 0 };

		const int W = DIBSecWidth;
		const int H = DIBSecHeight;

		double pupilDiameter_px = g_AOSACAParams->PUPIL_FIT_SIZE_MICRONS /
			g_AOSACAParams->MICRONS_PER_PIXEL *
			g_AOSACAParams->MAGNIFICATION;
		double pupilRadius_px = pupilDiameter_px / 2.0;

		// Pupil properties (in image coordinate space)
		float cx_img = static_cast<float>(g_AOSACAParams->PUPIL_CENTER.x);
		float cy_img = static_cast<float>(g_AOSACAParams->PUPIL_CENTER.y);

		// Defensive: if pupil radius <= 0 or center outside image, fall back to whole image
		bool usePupilMask = (pupilRadius_px > 0.5) &&
			(cx_img + pupilRadius_px >= 0) && (cx_img - pupilRadius_px < W) &&
			(cy_img + pupilRadius_px >= 0) && (cy_img - pupilRadius_px < H);

		if (usePupilMask)
		{
			float r2 = static_cast<float>(pupilRadius_px * pupilRadius_px);

			#undef min
			#undef max

			// Loop only inside bounding box of pupil
			int x0 = std::max(0, int(cx_img - pupilRadius_px));
			int x1 = std::min(W - 1, int(cx_img + pupilRadius_px));
			int y0 = std::max(0, int(cy_img - pupilRadius_px));
			int y1 = std::min(H - 1, int(cy_img + pupilRadius_px));

			for (int y = y0; y <= y1; ++y)
			{
				float dy = (float)y - cy_img;
				float dy2 = dy * dy;

				// pointer math micro-optimization (optional)
				int base = y * W;
				for (int x = x0; x <= x1; ++x)
				{
					float dx = (float)x - cx_img;
					float dist2 = dx * dx + dy2;

					// inside circular pupil?
					if (dist2 <= r2)
					{
						BYTE val = pImg[base + x];
						histogram[val]++;
					}
				}
			}
		}
		else
		{
			// fallback: use full image
			int nPixels = W * H;
			for (int i = 0; i < nPixels; ++i)
				histogram[pImg[i]]++;
		}

		// Find peak value for scaling
		int maxVal = 1;
		for (int i = 0; i < HIST_SIZE; ++i)
			if (histogram[i] > maxVal)
				maxVal = histogram[i];

		// Build smoothed point set
		REAL histHeight = 100.0f; // pixels high for the overlay
		REAL histScaleX = (REAL)DIBSecWidth / (HIST_SIZE - 1);
		// logarithmic, otherwise the few bright spot pixels vanish next to the dark background
		REAL histScaleY = (REAL)histHeight / (REAL)log10(1. + maxVal);

		std::vector<PointF> histPoints;
		histPoints.reserve(HIST_SIZE);

		for (int i = 0; i < HIST_SIZE; ++i)
		{
			REAL x = i * histScaleX;
			// invert y so 0 is bottom of the plotted area (we translate in flipped space below)
			REAL y = (REAL)log10(1. + histogram[i]) * histScaleY;
			histPoints.push_back(PointF(x, y));
		}

		// Draw histogram at bottom histHeight px in the flipped coordinate system
		GraphicsState oldState = imagedisp->Save();

		Matrix histMatrix;
		// Because the global transform already flips vertically,
		// translate upward (in flipped space) so the histogram appears at the visual bottom.
		histMatrix.Translate(0.0f, (REAL)(5.0f), MatrixOrderAppend);
		imagedisp->MultiplyTransform(&histMatrix);

		// Optional: semi-transparent background strip for readability
		// SolidBrush bgBrush(Color(100, 0, 0, 0));
		// RectF bgRect(0.0f, 0.0f, (REAL)DIBSecWidth, histHeight + 6.0f);
		// imagedisp->FillRectangle(&bgBrush, bgRect);

		// Bright orange interpolated line
		Pen histPen(Color(255, 255, 140, 0), 2.0f);
		histPen.SetLineJoin(LineJoinRound);
		histPen.SetStartCap(LineCapRound);
		histPen.SetEndCap(LineCapRound);
		imagedisp->SetSmoothingMode(SmoothingModeHighQuality);

		// Draw smoothed line
		if (histPoints.size() > 1)
			imagedisp->DrawCurve(&histPen, histPoints.data(), (INT)histPoints.size(), 0.25f);

		imagedisp->Restore(oldState);

		//draw searchboxes
		if(m_bDrawSearchBoxes)
		{
			double* dBoxCenters;
			unsigned short* usSearchArray;
			dBoxCenters = g_centroids->get_SearchBoxCenters();
			usSearchArray = g_centroids->get_SearchArray();
			imagedisp->Flush(FlushIntentionSync);	// GDI+ drawing done before GDI draws on the same DC
			CDC *cdc = CDC::FromHandle(m_hMemDC);
			CBrush boxBrush(RGB(128, 128, 0));
			for (short indexx=0; indexx<g_AOSACAParams->LENSLETGRID; indexx++)
				for (short indexy=0; indexy<g_AOSACAParams->LENSLETGRID; indexy++)
					if (usSearchArray[indexy*g_AOSACAParams->LENSLETGRID+indexx] == 1)
					{
						CRect box = ROIRect(dBoxCenters[indexx<<1], dBoxCenters[(indexy<<1)+1]);
						cdc->FrameRect(&box, &boxBrush);
					}
			GdiFlush();

			// draw pupil as orange circle using GDI+
			double pupilDiameter_px = g_AOSACAParams->PUPIL_FIT_SIZE_MICRONS /
										g_AOSACAParams->MICRONS_PER_PIXEL *
										g_AOSACAParams->MAGNIFICATION * m_dZoom;
			double pupilRadius_px = pupilDiameter_px / 2.0;

			// pixel index -> centre of that pixel on screen
			float cx = static_cast<float>(ToScreenX(g_AOSACAParams->PUPIL_CENTER.x + 0.5));
			float cy = static_cast<float>(g_AOSACAParams->IMAGE_HEIGHT_PIX - ToScreenY(g_AOSACAParams->PUPIL_CENTER.y + 0.5)); // vertical flip correction

			Pen pupilPen(Color(255, 255, 129, 0), 1.0f);
			imagedisp->SetSmoothingMode(SmoothingModeHighQuality);
			imagedisp->DrawEllipse(&pupilPen,
				cx - static_cast<float>(pupilRadius_px),
				cy - static_cast<float>(pupilRadius_px),
				static_cast<float>(pupilDiameter_px),
				static_cast<float>(pupilDiameter_px));

			m_bDrawSearchBoxes = false;
		}		
		//draw centroids and / or spot ROIs
		if ((m_bDrawCentroids || m_bShowROIs) && g_centroids->IsSearchArrayReady())
		{
			std::vector<double> dCentroids;
			std::vector<unsigned char> bCentFound, bUseCentroid;
			short	sTotalCentroids;
			short	sGeoCentind;
			if (m_bUseLoopFrame)
			{
				// copies made by the AO thread together with the frame
				dCentroids = m_vLoopCentroids;
				bCentFound = m_vLoopFound;
				bUseCentroid = m_vLoopUse;
				sGeoCentind = m_sLoopGeoInd;
				sTotalCentroids = (short)bCentFound.size();
			}
			else
			{
				sTotalCentroids = g_centroids->get_TotalCentCount();
				const double *cent = g_centroids->get_Centroids(sGeoCentind);
				const bool *found = g_centroids->get_CentFound();
				const bool *use = g_centroids->get_UseCentroids();
				dCentroids.assign(cent, cent + 2 * sTotalCentroids);
				bCentFound.assign(found, found + sTotalCentroids);
				bUseCentroid.assign(use, use + sTotalCentroids);
			}

			imagedisp->Flush(FlushIntentionSync);	// GDI+ drawing done before GDI draws on the same DC
			CDC *cdc = CDC::FromHandle(m_hMemDC);

			// spot ROIs: the search windows of the centroiding, red if no spot was found
			if (m_bShowROIs)
			{
				std::vector<double> ref(2 * sTotalCentroids);
				g_centroids->get_RefPoints(ref.data());
				CBrush roiBrush(RGB(128, 128, 0)), missingBrush(RGB(255, 0, 0));
				for (int i = 0; i < sTotalCentroids; i++)
				{
					if (!bUseCentroid[i])
						continue;
					CRect roi = ROIRect(ref[i], ref[i + sTotalCentroids]);
					cdc->FrameRect(&roi, (m_bDrawCentroids && !bCentFound[i]) ? &missingBrush : &roiBrush);
				}
			}

			// centroid markers: 4 dots around the centroid, so the spot itself stays visible
			for (int i = 0; i < sTotalCentroids && m_bDrawCentroids; i++)
			{
				if (!bUseCentroid[i])
					continue;
				// centroids are pixel indices, pixel i is drawn on screen from ToScreenX(i) to ToScreenX(i + 1)
				long x = (long) floor(ToScreenX(dCentroids[i] + 0.5));
				long y = (long) floor(ToScreenY(dCentroids[i + sTotalCentroids] + 0.5));
				if (bCentFound[i])
				{
					COLORREF c = (i == sGeoCentind) ? RGB(30,144,255) : RGB(0,255,0);
					cdc->SetPixelV(x, y-3, c);
					cdc->SetPixelV(x, y+3, c);
					cdc->SetPixelV(x-3, y, c);
					cdc->SetPixelV(x+3, y, c);
				}
				else if (!m_bShowROIs)	// with ROIs shown the red ROI marks it
				{
					cdc->SetPixelV(x-2, y-2, RGB(255,0,0));
					cdc->SetPixelV(x-2, y+2, RGB(255,0,0));
					cdc->SetPixelV(x+2, y-2, RGB(255,0,0));
					cdc->SetPixelV(x+2, y+2, RGB(255,0,0));
				}
			}

			m_bDrawCentroids = false;
		}
		// put an orange spot (2 x 2 screen pixels) in camera center
		imagedisp->Flush(FlushIntentionSync);
		CDC *cdc = CDC::FromHandle(m_hMemDC);
		cdc->FillSolidRect((int)floor(ToScreenX(DIBSecWidth / 2) + 0.5) - 1, (int)floor(ToScreenY(DIBSecHeight / 2) + 0.5) - 1,
			2, 2, RGB(255, 129, 0));
		m_BUpdate = false;
	}
	// copy the finished image to the screen in one step (also repaints the last frame after the window was covered)
	CDC *screen = Display->GetDC();
	BitBlt(screen->GetSafeHdc(), 0, 0, g_AOSACAParams->IMAGE_WIDTH_PIX, g_AOSACAParams->IMAGE_HEIGHT_PIX, m_hMemDC, 0, 0, SRCCOPY);
	Display->ReleaseDC(screen);

	// Do not call CDialogEx::OnPaint() for painting messages
}

LRESULT CWFSImageDlg::OnUpdateWindow(WPARAM wParam, LPARAM lParam)
{
	m_msgID = lParam;

	switch (m_msgID) {
	case UPDATE_WINDOW:
		m_BUpdate = true;
		OnPaint();
		//Invalidate(false);
		break;
	case UPDATE_LOOP_FRAME:		// frame from the AO thread, see SetLoopFrame
		m_BUpdate = true;
		m_bUseLoopFrame = true;
		m_bDrawCentroids = m_bLoopDrawCentroids;
		OnPaint();
		m_bUseLoopFrame = false;
		break;
	default:
		break;
	}
	
	return 0;
}

////////////////////////////
// User defined functions //
////////////////////////////

void CWFSImageDlg::InitParam() 
{	
	SetWFSImageColor();	
	Display = GetDlgItem(IDH_WFSIMAGE);
	//this->GetClientRect(&m_imagedisp_rect);
	m_slx = 2;
	m_sly = 40;
	Display->SetWindowPos(NULL, m_slx, m_sly, g_AOSACAParams->IMAGE_WIDTH_PIX, g_AOSACAParams->IMAGE_HEIGHT_PIX, SWP_FRAMECHANGED);
	//Display->GetClientRect(&m_imagedisp_rect);
	//m_WFImageDisp.GetClientRect(&m_imagedisp_rect);
	CDC *screen = Display->GetDC();
	m_hMemDC = CreateCompatibleDC(screen->GetSafeHdc());
	BITMAPINFO viewInfo = {};
	viewInfo.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
	viewInfo.bmiHeader.biWidth = DIBSecWidth;
	viewInfo.bmiHeader.biHeight = -DIBSecHeight;	// top-down: row 0 is the top row, like the camera image
	viewInfo.bmiHeader.biPlanes = 1;
	viewInfo.bmiHeader.biBitCount = 32;
	viewInfo.bmiHeader.biCompression = BI_RGB;
	m_hMemBmp = CreateDIBSection(screen->GetSafeHdc(), &viewInfo, DIB_RGB_COLORS, (void**)&m_pViewBits, NULL, 0);
	m_hOldMemBmp = SelectObject(m_hMemDC, m_hMemBmp);
	Display->ReleaseDC(screen);
	imagedisp = new Graphics(m_hMemDC);
	matrix = new Matrix(1,0,0,-1,0,0); // Method1
	matrix->Translate(0,g_AOSACAParams->IMAGE_HEIGHT_PIX,MatrixOrderAppend); // Method1
	imagedisp->SetPixelOffsetMode(PixelOffsetModeHalf);
	imagedisp->SetTransform(matrix); // Method1

	/*
	if( m_CMapBargraybmp.m_hObject == 0 && m_CMapBargraybmp.LoadBitmap( IDB_GRAYCMAP ) )  
	{
		m_CMapBargray.SetBitmap( m_CMapBargraybmp );
	}
	if( m_CMapBarsummerbmp.m_hObject == 0 && m_CMapBarsummerbmp.LoadBitmap( IDB_SUMCMAP ) )  
	{
		m_CMapBarsummer.SetBitmap( m_CMapBarsummerbmp );
	}
	m_CMapBargray.SetWindowPos(NULL, m_slx, 5, 510, 20, SWP_FRAMECHANGED);
	m_CMapBarsummer.SetWindowPos(NULL, m_slx, 5, 510, 20, SWP_FRAMECHANGED);
	*/
}

void CWFSImageDlg::setCapture_ImageDlg(void)
{
	SetCapture();
}

void CWFSImageDlg::setCursor_ImageDlg(int val)
{
	if(val == ARROW)
		SetCursor(LoadCursor(NULL,  MAKEINTRESOURCE(IDC_ARROW)));
	else
		SetCursor(LoadCursor(NULL,  MAKEINTRESOURCE(IDC_CROSS)));
}

void CWFSImageDlg::releaseCapture_ImageDlg(void)
{
	ReleaseCapture();
}

void CWFSImageDlg::SetWFSImageColor()
{
	if (g_AOSACAParams->g_last_click == LIVE)
	{
		CEvent waitEvent;
		ResetEvent(g_AOSACAParams->g_ehCamLive);
		::WaitForSingleObject(waitEvent, g_AOSACAParams->EXPOSURE_MS<<1);
	}
	if (bmi != NULL)
	{
		delete bmi;
		bmi = NULL;
	}
	bmi = (BITMAPINFO *)new BYTE[sizeof(BITMAPINFO) + UCHAR_MAX * sizeof(RGBQUAD)];
	bmi->bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
	bmi->bmiHeader.biWidth = DIBSecWidth;
	bmi->bmiHeader.biHeight = DIBSecHeight;
	bmi->bmiHeader.biPlanes = 1;
	bmi->bmiHeader.biBitCount = (WORD)BitsPerPixel;
	bmi->bmiHeader.biCompression = BI_RGB;
	bmi->bmiHeader.biSizeImage = 0;//Stride * abs(DIBSecHeight);
	bmi->bmiHeader.biXPelsPerMeter = 0;
	bmi->bmiHeader.biYPelsPerMeter = 0;
	bmi->bmiHeader.biClrUsed = 0;
	bmi->bmiHeader.biClrImportant = 0;
	memcpy(bmi->bmiColors, g_AOSACAParams->USECOLORMAP?g_AOSACAParams->summercmap:g_AOSACAParams->greyscale, 256*sizeof(RGBQUAD));
	if (g_AOSACAParams->g_last_click == LIVE)
		SetEvent(g_AOSACAParams->g_ehCamLive);
	//m_CMapBarsummer.ShowWindow(g_AOSACAParams->USECOLORMAP);
	//m_CMapBargray.ShowWindow(!g_AOSACAParams->USECOLORMAP);
}