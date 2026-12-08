#pragma once
#include "afxwin.h"
#include "OpenGLControl.h"
#include <vector>

#define MOUSE_ADJUST_X	5
#define MOUSE_ADJUST_Y	5
#define WFS_ZOOM_MAX	64.		// screen pixels per camera pixel

#include "AOSACADlg.h"

// CWFSImageDlg dialog

class CWFSImageDlg : public CDialogEx
{
DECLARE_DYNAMIC(CWFSImageDlg)

public:
	CWFSImageDlg(CWnd* pParent = NULL);   // standard constructor
	virtual ~CWFSImageDlg();
	// User defined functions & variables
	bool		m_bDrawSearchBoxes;
	bool		m_bDrawCentroids;
	bool		m_bShowROIs;		// View > Show Spot ROIs
	void		setCapture_ImageDlg(void);
	void		releaseCapture_ImageDlg(void);
	void		setCursor_ImageDlg(int val);
	void		InitParam();
	void		SetWFSImageColor();
	// AO thread: copy frame and centroids for the next UPDATE_LOOP_FRAME paint.
	// Only called while no loop frame paint is pending (see CAOSACADlg::RequestLoopDisplay).
	void		SetLoopFrame(const BYTE *img, bool drawCentroids);
	// Image drawn by the last paint (valid until the next frame is drawn), used by the spot intensity map
	const BYTE*	GetShownImage() { return m_pShownImage; }

private:
	CAOSACADlg	*m_pParent;
	BOOL		m_BUpdate;	
	LONG		DIBSecWidth;
	LONG		DIBSecHeight;
	LONG		BitsPerPixel;
	LONG		Stride;
	BITMAPINFO*	bmi;			// only its colormap is used
	unsigned char*	m_ubData;		// frame handed over by the AO thread
	bool		m_bUseLoopFrame;	// paint m_ubData and the centroid copies below
	bool		m_bLoopDrawCentroids;
	std::vector<double>			m_vLoopCentroids;
	std::vector<unsigned char>	m_vLoopFound;
	std::vector<unsigned char>	m_vLoopUse;
	short		m_sLoopGeoInd;
	const BYTE*	m_pShownImage;
	short		m_slx;
	short		m_sly;
	long		m_msgID;
	// off-screen image: everything is drawn here and then copied to the screen at once (no flicker)
	HDC			m_hMemDC;
	HBITMAP		m_hMemBmp;		// 32 bit top-down DIB section, pixels in m_pViewBits
	HGDIOBJ		m_hOldMemBmp;
	RGBQUAD*	m_pViewBits;
	Graphics*	imagedisp;		// draws on m_hMemDC
	RECT		m_imagedisp_rect;
	Matrix*		matrix;
	CWnd*		Display;
	Pen*		m_gdiPenRed;
	Pen*		m_gdiPenWhite;

	// Zoom: the shown part of the image starts at image coordinate (m_dViewX, m_dViewY) and is drawn
	// with m_dZoom screen pixels per camera pixel. Image coordinates: pixel i covers [i, i+1).
	double		m_dZoom;
	double		m_dViewX;
	double		m_dViewY;
	bool		m_bPanning;			// left button down while zoomed
	bool		m_bDragged;			// ... and moved, so it is no click
	CPoint		m_ptDragStart;
	double		m_dDragViewX;
	double		m_dDragViewY;
	bool		m_bLastDrawCentroids;	// what the last frame showed, for redrawing it with a new view
	bool		m_bLastDrawSearchBoxes;
	double		ToScreenX(double x) const { return (x - m_dViewX) * m_dZoom; }
	double		ToScreenY(double y) const { return (y - m_dViewY) * m_dZoom; }
	CDPoint		ToImagePixel(CPoint screen) const;
	CDPoint		ToImagePosition(CPoint screen) const;
	bool		InImage(CPoint screen) const;
	CRect		ROIRect(double refx, double refy) const;
	void		SetView(double zoom, double viewX, double viewY);
	void		ZoomToROI(CDPoint pixel);
	void		Redraw();
	//CBitmap		m_CMapBargraybmp; 
	//CBitmap		m_CMapBarsummerbmp; 

	void		ClearImageArea();

// Dialog Data
	enum { IDD = IDD_WFSIMAGE };

protected:
	virtual void DoDataExchange(CDataExchange* pDX);    // DDX/DDV support	
	afx_msg LRESULT	OnUpdateWindow(WPARAM wParam, LPARAM lParam);
	afx_msg void OnClose();
	afx_msg void OnMouseMove(UINT nFlags, CPoint point);
	afx_msg void OnLButtonUp(UINT nFlags, CPoint point);
	afx_msg void OnLButtonDown(UINT nFlags, CPoint point);
	afx_msg void OnRButtonUp(UINT nFlags, CPoint point);
	afx_msg BOOL OnMouseWheel(UINT nFlags, short zDelta, CPoint pt);

	DECLARE_MESSAGE_MAP()
public:
	virtual BOOL OnInitDialog();
	CStatic m_WFImageDisp;
	afx_msg void OnPaint();
	afx_msg BOOL OnEraseBkgnd(CDC* pDC);
	CStatic m_CMapBargray;
	CStatic m_CMapBarsummer;
};