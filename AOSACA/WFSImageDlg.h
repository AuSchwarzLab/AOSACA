#pragma once
#include "afxwin.h"
#include "OpenGLControl.h"
#include <vector>

#define MOUSE_ADJUST_X	5
#define MOUSE_ADJUST_Y	5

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
	BITMAPINFO*	bmi;
	BYTE*		pDIBSectionBits;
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
	HBITMAP		hbm;
	long		m_msgID;
	// off-screen image: everything is drawn here and then copied to the screen at once (no flicker)
	HDC			m_hMemDC;
	HBITMAP		m_hMemBmp;
	HGDIOBJ		m_hOldMemBmp;
	Graphics*	imagedisp;		// draws on m_hMemDC
	Bitmap*		offscreenBitmap;
	RECT		m_imagedisp_rect;
	Matrix*		matrix;
	CWnd*		Display;	
	Pen*		m_gdiPenRed;
	Pen*		m_gdiPenWhite;
	Pen*		m_gdiPenYellow;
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

	DECLARE_MESSAGE_MAP()
public:
	virtual BOOL OnInitDialog();
	CStatic m_WFImageDisp;
	afx_msg void OnPaint();
	afx_msg BOOL OnEraseBkgnd(CDC* pDC);
	CStatic m_CMapBargray;
	CStatic m_CMapBarsummer;
};