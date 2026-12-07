// Centroid.cpp: implementation of the CCentroid class.
//////////////////////////////////////////////////////////////////////
#include "stdafx.h"
#include "AOSACA.h"
#include "Centroid.h"

#ifdef _DEBUG
#undef THIS_FILE
static char THIS_FILE[]=__FILE__;
#define new DEBUG_NEW
#endif

//Optivec library headers
#include "VecALL.h"
#include "MatALL.h"

#include <fstream>
#include <sstream>
#include <string>
#include <algorithm>

// Beam diameter on the DM for the full pupil (PUPIL_FIT_SIZE_MICRONS), it fills the DM97-15 aperture.
// Converts pupil sizes to the DM for the actuator masks.
#define DM_BEAM_DIAMETER_MICRONS	13500.

extern AOSACAParams	*g_AOSACAParams;
//**********************************************************************************************************
// sub-class CMasterCentroid
//**********************************************************************************************************
CMasterCentroid::~CMasterCentroid()
{
	delete [] m_dCentroidV;
	delete [] m_dRef_centersV;
	delete [] m_bUse_centroid;
	delete [] m_bFound;
	delete [] m_dAverageintensity;
	delete [] m_sPeakintensity;
	m_sFound_cent_count = 0;
	m_sUse_cent_count = 0;
}

CMasterCentroid::CMasterCentroid()
{
}

CMasterCentroid::CMasterCentroid(short size)
{
	m_dCentroidV = new double[size<<1];
	memset(m_dCentroidV, 0, (size<<1)*sizeof(double));
	m_dRef_centersV = new double[size<<1];
	memset(m_dRef_centersV, 0, (size<<1)*sizeof(double));
	m_bUse_centroid = new bool[size];
	memset(m_bUse_centroid, 0, size*sizeof(bool));
	m_bFound = new bool[size];
	memset(m_bFound, 0, size*sizeof(bool));
	m_dAverageintensity = new double[size];
	memset(m_dAverageintensity, 0, size*sizeof(double));
	m_sPeakintensity = new unsigned short[size];
	memset(m_sPeakintensity, 0, size*sizeof(unsigned short));
	m_sFound_cent_count = 0;
	m_sUse_cent_count = 0;
	m_sGeo_cent_ind = -1;
}

//**********************************************************************************************************
// Construction/Destruction
//**********************************************************************************************************

CCentroid::CCentroid()
{
	//////////////////////////////////////
	m_centroid_matrix		= NULL;
	m_dPmat					= NULL;
	m_dUmat_S				= NULL;
	m_dVmat_S				= NULL;
	m_dWImat_S				= NULL;
	m_dWImat_S_cpy			= NULL;
	m_bRecon				= false;
	m_dReconM				= NULL;
	m_dErrV					= NULL;
	m_dRefPhiV				= NULL;
	m_dPhiV					= NULL;
//	m_dZ4DefocusV			= NULL;
	m_dZM					= NULL;
	m_dZAbber				= NULL;
	m_nModestoZero			= 0;
	m_dBox_center			= NULL;
	m_sGrid_array			= NULL;	//temporary variable for Wolf's WFS camera, must be removed once the camera is updated
	m_usSearch_array		= NULL;
	m_sMinCent				= 0;
	m_bMinCent				= false;
	m_bPMatReady			= false;	
	m_dXYSlopeV				= NULL;
	m_bWFSMask				= NULL;
	m_nWFS_index			= NULL;
	m_dReconM_fullpupil		= NULL;  
	m_dWFS_Lens_Position_mm	= NULL;
	m_bRenewPmat = false;
	m_bPenalizeTipTilt = false;
	m_dPmat_Zernike			= NULL;
	m_dPmat_rcZero			= NULL;
	m_dReconM_Zer			= NULL;	
	m_dPmat_new				= NULL;
	m_dPmatT				= NULL;

	//added by Francesco 2016
	m_lPupilPending = 0;
	m_dPendingPupil = 0.;
	m_sPendingMinCent = 0;
	m_dActMask = NULL;
	m_dActMaskFull = NULL;
	m_dAct_Positions_um_squared = NULL;
	m_bUse_actuator = NULL;
	//end

	InitializeCentroidSystemParameters();


/////////added by Jim 2015
	m_dXYSlopeV				= NULL;
	m_bReconM_Zer_ready=false;
	m_bRenewPmat=false;
	m_bPenalizeTipTilt=false;
	m_bPmat_Zernike_ready=false;
	m_dReconM_fullpupil=NULL;
	pupil_usedforcorrection=g_AOSACAParams->PUPIL_FIT_SIZE_MICRONS/1000;
////////
}

CCentroid::~CCentroid()
{
	if (m_centroid_matrix != NULL) delete m_centroid_matrix;
	if (m_usSearch_array != NULL) delete [] m_usSearch_array;
	if (m_dBox_center != NULL) delete [] m_dBox_center;
	if (m_sGrid_array != NULL) delete [] m_sGrid_array;	//temporary variable for Wolf's WFS camera, must be removed once the camera is updated
	if (m_dUmat_S != NULL) delete [] m_dUmat_S;
	if (m_dVmat_S != NULL) delete [] m_dVmat_S;
	if (m_dWImat_S != NULL) delete [] m_dWImat_S;
	if (m_dWImat_S_cpy != NULL) delete [] m_dWImat_S_cpy;
	if (m_dErrV != NULL) delete [] m_dErrV;
	if (m_dZAbber != NULL) delete [] m_dZAbber, m_dZAbber=NULL;

}

//**********************************************************************************************************
//Parameter setting routines
//**********************************************************************************************************
void CCentroid::SetUserCenterPoint(float pupil_dia)
{
	Reset_Master_Centroid();
	Make_Search_Array(pupil_dia);
}

//**********************************************************************************************************

bool CCentroid::InitializeCentroidSystemParameters()
{	
	// The following two arrays are initialized only once and even if the optical parameters are changed,
	// the system parameters can be re-initialized time and again without re-allocating these 
	// resources.
	m_dBox_center = new double[g_AOSACAParams->LENSLETGRID<<1];
	memset(m_dBox_center, 0, (g_AOSACAParams->LENSLETGRID<<1)*sizeof(double));
	m_sGrid_array = new short[g_AOSACAParams->LENSLETGRID*g_AOSACAParams->LENSLETGRID];					//temporary variable for Wolf's WFS camera, must be removed once the camera is updated
	memset(m_sGrid_array, -1, (g_AOSACAParams->LENSLETGRID*g_AOSACAParams->LENSLETGRID)*sizeof(short));	//temporary variable for Wolf's WFS camera, must be removed once the camera is updated
	m_dErrV = new double[(g_AOSACAParams->NUMACTS)];
	memset(m_dErrV, 0, ((g_AOSACAParams->NUMACTS))*sizeof(double));
	m_usSearch_array = new unsigned short [(g_AOSACAParams->LENSLETGRID)*(g_AOSACAParams->LENSLETGRID)];
	memset(m_usSearch_array, 0, ((g_AOSACAParams->LENSLETGRID)*(g_AOSACAParams->LENSLETGRID))*sizeof(unsigned short));
	m_dZAbber = new double[MAX_TERM_NUMBER+1];
	memset(m_dZAbber, 0, (MAX_TERM_NUMBER+1)*sizeof(double));	
	memset(m_bDisableZernike, 0, sizeof(m_bDisableZernike));
	memset(m_dUserZernike, 0, sizeof(m_dUserZernike));
	return true;
}

void CCentroid::UnInitialize_Matrices()
{
	if (m_dPmat != NULL) delete [] m_dPmat, m_dPmat=NULL;
	if (m_dReconM != NULL) delete [] m_dReconM, m_dReconM=NULL;
	if (m_dRefPhiV != NULL) delete [] m_dRefPhiV, m_dRefPhiV=NULL;
	if (m_dPhiV != NULL) delete [] m_dPhiV, m_dPhiV=NULL;
//	if (m_dZ4DefocusV != NULL) delete [] m_dZ4DefocusV, m_dZ4DefocusV=NULL;
	if (m_dZM != NULL) delete [] m_dZM, m_dZM=NULL;	
	if (m_dPmat_rcZero != NULL) delete[] m_dPmat_rcZero, m_dPmat_rcZero = NULL; // added by Francesco 2016

////////added by Jim 2015
	//for Southwell
	if (m_dXYSlopeV != NULL) delete [] m_dXYSlopeV;
	if (m_bWFSMask != NULL) delete [] m_bWFSMask;
	if (m_nWFS_index != NULL) delete [] m_nWFS_index;
	if (m_dPmat_new != NULL) delete [] m_dPmat_new;
	if (m_dPmatT != NULL) delete [] m_dPmatT;
	if (m_dWFS_Lens_Position_mm != NULL) delete [] m_dWFS_Lens_Position_mm;
	//for Zernike control
	if (m_dPmat_Zernike != NULL) delete [] m_dPmat_Zernike, m_dPmat_Zernike=NULL;
	if (m_dReconM_Zer != NULL) delete [] m_dReconM_Zer, m_dReconM_Zer=NULL;
	if (m_dReconM_fullpupil != NULL) delete [] m_dReconM_fullpupil, m_dReconM_fullpupil=NULL;
///////////	

	//added by Francesco 2016	
	if (m_dActMask != NULL) delete[] m_dActMask;
	if (m_dActMaskFull != NULL) delete[] m_dActMaskFull;
	if (m_dAct_Positions_um_squared != NULL) delete[] m_dAct_Positions_um_squared;
	if (m_bUse_actuator != NULL) delete[] m_bUse_actuator;
	//end
}

void CCentroid::Initialize_Matrices()
{
	short size = m_nTotalCentroids<<1;
	m_dPmat = new double[size*(g_AOSACAParams->NUMACTS)];
	memset(m_dPmat, 0, (size*(g_AOSACAParams->NUMACTS))*sizeof(double));
	//added by Francesco 2016
	m_dPmat_rcZero = new double[size*(g_AOSACAParams->NUMACTS)];
	memset(m_dPmat_rcZero, 0, (size*(g_AOSACAParams->NUMACTS)) * sizeof(double));
	//end
	m_dReconM = new double[(g_AOSACAParams->NUMACTS)*size];
	memset(m_dReconM, 0, ((g_AOSACAParams->NUMACTS)*size)*sizeof(double));
	m_dRefPhiV = new double[size];
	memset(m_dRefPhiV, 0, size*sizeof(double));
	m_dPhiV = new double[size+1];
	memset(m_dPhiV, 0, (size+1)*sizeof(double));
//	m_dZ4DefocusV = new double[size];
//	memset(m_dZ4DefocusV, 0, (size)*sizeof(double));
	m_dZM = new double[size*(MAX_TERM_NUMBER+1)];
	memset(m_dZM, 0, (size*(MAX_TERM_NUMBER+1))*sizeof(double));
////////added by Jim 2015
	//for Southwell
	m_dXYSlopeV = new double[size];
	memset(m_dXYSlopeV, 0, (size)*sizeof(double));
	m_bWFSMask	= new bool[g_AOSACAParams->LENSLETGRID*g_AOSACAParams->LENSLETGRID];
	memset(m_bWFSMask, 0, ( g_AOSACAParams->LENSLETGRID*g_AOSACAParams->LENSLETGRID)*sizeof(bool));
	m_nWFS_index	= new short[g_AOSACAParams->LENSLETGRID*g_AOSACAParams->LENSLETGRID];
	memset(m_nWFS_index, 0, ( g_AOSACAParams->LENSLETGRID*g_AOSACAParams->LENSLETGRID)*sizeof(short));
	m_dPmat_new = new double[size*(g_AOSACAParams->NUMACTS)];
	memset(m_dPmat_new, 0, (size*(g_AOSACAParams->NUMACTS))*sizeof(double));
	m_dPmatT = new double[size*(g_AOSACAParams->NUMACTS)];
	memset(m_dPmatT, 0, (size*(g_AOSACAParams->NUMACTS))*sizeof(double));
	m_dWFS_Lens_Position_mm=new double[size];
	memset(m_dWFS_Lens_Position_mm, 0, (m_nTotalCentroids)*sizeof(double));
	m_dReconM_fullpupil = new double[(g_AOSACAParams->NUMACTS)*size];
	memset(m_dReconM_fullpupil, 0, ((g_AOSACAParams->NUMACTS)*size)*sizeof(double));
	//added by Francesco 2016
	short sizeDM_Grid_Squared = g_AOSACAParams->DMGRID*g_AOSACAParams->DMGRID;
	m_dActMask = new double[sizeDM_Grid_Squared];
	memset(m_dActMask, 0, (sizeDM_Grid_Squared) * sizeof(double));
	m_dActMaskFull = new double[sizeDM_Grid_Squared];
	memset(m_dActMaskFull, 0, (sizeDM_Grid_Squared) * sizeof(double));
	m_dAct_Positions_um_squared = new double[sizeDM_Grid_Squared];
	memset(m_dAct_Positions_um_squared, 0, (sizeDM_Grid_Squared) * sizeof(double));
	m_bUse_actuator = new bool[g_AOSACAParams->NUMACTS];
	memset(m_bUse_actuator, 0, (g_AOSACAParams->NUMACTS) * sizeof(bool));
	//end
	//////for Zernike control
	m_dPmat_Zernike = new double[MAX_TERM_NUMBER*(g_AOSACAParams->NUMACTS)];
	memset(m_dPmat_Zernike, 0, (MAX_TERM_NUMBER*(g_AOSACAParams->NUMACTS))*sizeof(double));
	m_dReconM_Zer = new double[(g_AOSACAParams->NUMACTS)*MAX_TERM_NUMBER];
	memset(m_dReconM_Zer, 0, ((g_AOSACAParams->NUMACTS)*MAX_TERM_NUMBER)*sizeof(double));
////////////	
}

// Counts non-empty rows and the values in the first row of a matrix text file.
// Returns false if the file can not be opened.
static bool GetMatrixFileSize(const CString& filename, int& rows, int& cols)
{
	rows = cols = 0;
	std::ifstream infile((LPCTSTR)filename);
	if (!infile.is_open())
		return false;
	std::string line;
	while (std::getline(infile, line))
	{
		std::istringstream iss(line);
		double value;
		int n = 0;
		while (iss >> value)
			n++;
		if (n == 0)
			continue;
		if (rows == 0)
			cols = n;
		rows++;
	}
	return true;
}

// Checks that a poke matrix file exists and matches the expected size, shows an error otherwise
static bool CheckPmatFile(const CString& filename, int expRows, int expCols)
{
	int rows, cols;
	g_AOSACAParams->g_stAppErrBuff.Empty();
	if (!GetMatrixFileSize(filename, rows, cols))
		g_AOSACAParams->g_stAppErrBuff.Format(_T("Failed to open %s"), (LPCTSTR)filename);
	else if (rows != expRows || cols != expCols)
		g_AOSACAParams->g_stAppErrBuff.Format(_T("Poke matrix %s has %d x %d entries, expected %d x %d.\n\n")
			_T("The number of lenslets changed since it was recorded (pupil center / pupil size). Generate a new poke matrix."),
			(LPCTSTR)filename, rows, cols, expRows, expCols);
	else
		return true;
	g_AOSACAParams->ShowError(MB_ICONERROR);
	return false;
}

bool CCentroid::Load_Pmat()
{
	m_bPMatReady = false;
	m_bRecon = false;
	m_bPmat_Zernike_ready = false;
	FILE* fp = nullptr;
	CString filename;

	// --- Load Zernike Poke Matrix ---
	filename = g_AOSACAParams->UtilsPath(_T("P_mat_Zernike") + g_AOSACAParams->SetupSuffix() + _T(".txt"));
	if (CheckPmatFile(filename, MAX_TERM_NUMBER, g_AOSACAParams->NUMACTS))
	{
		_tfopen_s(&fp, filename, _T("r"));
		if (fp)
		{
			MD_read(&m_dPmat_Zernike, MAX_TERM_NUMBER, g_AOSACAParams->NUMACTS, fp);
			fclose(fp);
			m_bPmat_Zernike_ready = true;
		}
	}

	// --- Load Standard Poke Matrix ---
	filename = g_AOSACAParams->UtilsPath(_T("P_mat") + g_AOSACAParams->SetupSuffix() + _T(".txt"));
	if (CheckPmatFile(filename, m_nTotalCentroids << 1, g_AOSACAParams->NUMACTS))
	{
		_tfopen_s(&fp, filename, _T("r"));
		if (fp)
		{
			MD_read(&m_dPmat, m_nTotalCentroids << 1, g_AOSACAParams->NUMACTS, fp);
			fclose(fp);
			Generate_PTPmat();
			m_bPMatReady = true;
		}
	}

	return m_bPMatReady;
}

bool CCentroid::Generate_Reconstructor()
{
	m_bRecon = false;
	double *temp;
	short i;
	//SVD		
	/////modified by Jim 2015   SVD(P_mat'*P_mat)
	temp = new double[(g_AOSACAParams->NUMACTS)*(g_AOSACAParams->NUMACTS)];
	memcpy(m_dWImat_S, m_dWImat_S_cpy, (g_AOSACAParams->NUMACTS)*(g_AOSACAParams->NUMACTS)*sizeof(double));
	for (i=1; i<m_nModestoZero; i++)
		m_dWImat_S[((g_AOSACAParams->NUMACTS)-i)*(g_AOSACAParams->NUMACTS)+((g_AOSACAParams->NUMACTS)-i)] = 0;

	MD_mulM(&temp, &m_dVmat_S, &m_dWImat_S, (g_AOSACAParams->NUMACTS), (g_AOSACAParams->NUMACTS), (g_AOSACAParams->NUMACTS));
	MD_mulMT(&temp, &temp, &m_dUmat_S,(g_AOSACAParams->NUMACTS), (g_AOSACAParams->NUMACTS), (g_AOSACAParams->NUMACTS));
	MD_mulMT(&m_dReconM, &temp, &m_dPmat, (g_AOSACAParams->NUMACTS), (g_AOSACAParams->NUMACTS), (m_nTotalCentroids<<1));
	MD_mulMT(&m_dReconM, &temp, &m_dPmat_rcZero, (g_AOSACAParams->NUMACTS), (g_AOSACAParams->NUMACTS), (m_nTotalCentroids << 1)); // added by Francesco 2016, Replaced m_dPmat to m_dPmat_rcZero
	///////////used for open loop
	if (pupil_usedforcorrection==g_AOSACAParams->PUPIL_FIT_SIZE_MICRONS/1000.)
	{
		memcpy(m_dWImat_S, m_dWImat_S_cpy, (g_AOSACAParams->NUMACTS)*(g_AOSACAParams->NUMACTS) * sizeof(double));
		for (i = 1; i<10/*modes to ignore for open loop correction*/; i++)
			m_dWImat_S[((g_AOSACAParams->NUMACTS) - i)*(g_AOSACAParams->NUMACTS) + ((g_AOSACAParams->NUMACTS) - i)] = 0;

		for (i=1; i<(short)((g_AOSACAParams->NUMACTS-20)); i++)
			m_dWImat_S[((g_AOSACAParams->NUMACTS)-i)*(g_AOSACAParams->NUMACTS)+((g_AOSACAParams->NUMACTS)-i)] = 0;		

		MD_mulM(&temp, &m_dVmat_S, &m_dWImat_S, (g_AOSACAParams->NUMACTS), (g_AOSACAParams->NUMACTS), (g_AOSACAParams->NUMACTS));
		MD_mulMT(&temp, &temp, &m_dUmat_S,(g_AOSACAParams->NUMACTS), (g_AOSACAParams->NUMACTS), (g_AOSACAParams->NUMACTS));
		MD_mulMT(&m_dReconM_fullpupil, &temp, &m_dPmat_rcZero, (g_AOSACAParams->NUMACTS), (g_AOSACAParams->NUMACTS), (m_nTotalCentroids << 1)); // added by Francesco 2016, Replaced m_dPmat to m_dPmat_rcZero
	}

	m_bRecon = true;
	delete [] temp, temp = NULL;
	return (m_bRecon);
}

void CCentroid::Generate_PTPmat()
{
	/////modified by Jim 2015  SVD(P_mat'*P_mat)
	unsigned long len=(g_AOSACAParams->NUMACTS);
	unsigned long ht=(g_AOSACAParams->NUMACTS);
	double *temp0,*m_dPmat_Copy;	
	temp0 = new double[len*ht];
	memset(temp0, 0, (len*ht)*sizeof(double));
	m_dPmat_Copy = new double[(m_nTotalCentroids<<1)*(g_AOSACAParams->NUMACTS)];
	memset(m_dPmat_Copy, 0, ((m_nTotalCentroids<<1)*(g_AOSACAParams->NUMACTS))*sizeof(double));

	memcpy(m_dPmat_Copy, m_dPmat, (m_nTotalCentroids<<1)*(g_AOSACAParams->NUMACTS)*sizeof(double));
	
	// added by Francesco 2016
	int count_bUse_actuator;
	count_bUse_actuator = 0;
	for (int col3 = 0; col3<(g_AOSACAParams->NUMACTS); col3++)
		{
		if (m_bUse_actuator[col3] == 0)
			 count_bUse_actuator++;
		}
	// end
	
	int boxindex, col;
	boxindex=0;
	for (boxindex=0;boxindex<m_nTotalCentroids;boxindex++)
	{
		if (m_centroid_matrix->m_bUse_centroid[boxindex] == 0)
		{
			for (col=0; col<(g_AOSACAParams->NUMACTS); col++)
			{
				m_dPmat_Copy[boxindex*(g_AOSACAParams->NUMACTS)+col]=0;
				m_dPmat_Copy[(m_nTotalCentroids+boxindex)*(g_AOSACAParams->NUMACTS)+col]=0;
			}				
		}	
		// added by Francesco 2016
		else
		{
			if (count_bUse_actuator != g_AOSACAParams->NUMACTS) // Make sure only to do this is m_bUse_actuator has been calculated before at least once and is not all false
			{
				for (col = 0; col < (g_AOSACAParams->NUMACTS); col++)
				{
					if (m_bUse_actuator[col] == 0)
					{
						m_dPmat_Copy[boxindex*(g_AOSACAParams->NUMACTS) + col] = 0;
						m_dPmat_Copy[(m_nTotalCentroids + boxindex)*(g_AOSACAParams->NUMACTS) + col] = 0;
					}
				}
			}
		}
		// end
	}

	memcpy(m_dPmat_rcZero, m_dPmat_Copy, (m_nTotalCentroids << 1)*(g_AOSACAParams->NUMACTS) * sizeof(double)); // added by Francesco 2016
	MD_TmulM(&temp0, &m_dPmat_rcZero, &m_dPmat_rcZero, (m_nTotalCentroids << 1), (g_AOSACAParams->NUMACTS), (g_AOSACAParams->NUMACTS));	// added by Francesco 2016, replaced Copy with rcZero	
	double u;
	u=0.01;
	if (m_bPmat_Zernike_ready && m_bPenalizeTipTilt)
	{
		//tip/tilt penalization
		double *P_tiptilt;	
		P_tiptilt = new double[len*ht];
		memset(P_tiptilt, 0, (len*ht)*sizeof(double));
		MD_TmulM( &P_tiptilt, &m_dPmat_Zernike, &m_dPmat_Zernike, 2, (g_AOSACAParams->NUMACTS), (g_AOSACAParams->NUMACTS) );
		//
		MD_mulC( &P_tiptilt, &P_tiptilt, (g_AOSACAParams->NUMACTS), (g_AOSACAParams->NUMACTS), u ) ;
		MD_addM( &temp0, &temp0, &P_tiptilt, (g_AOSACAParams->NUMACTS), (g_AOSACAParams->NUMACTS) );
		delete [] P_tiptilt,P_tiptilt=NULL;
	}

	if (m_dUmat_S == NULL)
	{
		m_dUmat_S = new double[ht*len];
		m_dWImat_S = new double[len*len];
		m_dWImat_S_cpy = new double[len*len];
		m_dVmat_S = new double[ len*len];
	}
	double *W, *MOne;
	W = new double[len];
	MOne = new double[ len*len];
	MD_equ1( &MOne, len);

	MD_SVdecompose( &m_dUmat_S, &m_dVmat_S, W, &temp0, ht, len);	
	MD_SVsort(&m_dUmat_S, &m_dVmat_S, W, &m_dUmat_S, &m_dVmat_S, W, ht, len);

	//any singular value less than tolerance are treated as zero
	unsigned int i;
	for (i=0; i<len; i++)
	{
		if (W[i]<0.0000000001)
		{
			W[i]=0;
		}
		else
		{
			W[i]=1/W[i];
		}
	}
	MD_mulMdia( &m_dWImat_S, &MOne, W, len, len);
	memcpy(m_dWImat_S_cpy, m_dWImat_S, len*len*sizeof(double));

	delete [] W, W = NULL;
	delete [] MOne, MOne = NULL;
	delete [] temp0, temp0 = NULL;
	delete [] m_dPmat_Copy, m_dPmat_Copy=NULL;
	
	m_bPMatReady = true;	
	Generate_Reconstructor();
}

void CCentroid::set_ModestoZero(short nummodes)
{
	m_nModestoZero = nummodes;
	m_bRecon&&m_bPMatReady?Generate_Reconstructor():0;
}

//**********************************************************************************************************
//Parameter retreival routines
//**********************************************************************************************************
short CCentroid::GetCentroidCount()
{
	return m_centroid_matrix->m_sFound_cent_count;
}

//**********************************************************************************************************
void CCentroid::Make_Search_Array (float pupil_dia)
{	
	double xcenterpoint, ycenterpoint;
	double *x, *y, *X, *Y;
	x = new double[g_AOSACAParams->LENSLETGRID];
	memset(x, 0, g_AOSACAParams->LENSLETGRID*sizeof(double));
	y = new double[g_AOSACAParams->LENSLETGRID];
	memset(y, 0, g_AOSACAParams->LENSLETGRID*sizeof(double));
	X = new double[g_AOSACAParams->LENSLETGRID*g_AOSACAParams->LENSLETGRID];
	memset(X, 0, g_AOSACAParams->LENSLETGRID*g_AOSACAParams->LENSLETGRID*sizeof(double));
	Y = new double[g_AOSACAParams->LENSLETGRID*g_AOSACAParams->LENSLETGRID];
	memset(Y, 0, g_AOSACAParams->LENSLETGRID*g_AOSACAParams->LENSLETGRID*sizeof(double));

	MD_Col_extract( x, &m_dBox_center, g_AOSACAParams->LENSLETGRID, 2, 1 );
	MD_transpose( &y, &x, g_AOSACAParams->LENSLETGRID, 1);
	MD_Col_extract( x, &m_dBox_center, g_AOSACAParams->LENSLETGRID, 2, 0 );
	
	//Mesh grid
	double *ones;
	ones = new double[g_AOSACAParams->LENSLETGRID];
	memset(ones, 0, g_AOSACAParams->LENSLETGRID*sizeof(double));
	VD_equC(ones, g_AOSACAParams->LENSLETGRID, 1.0);
	MD_mulM(&X, &ones, &x, g_AOSACAParams->LENSLETGRID, 1, g_AOSACAParams->LENSLETGRID);
	MD_mulMT(&Y, &y, &ones, g_AOSACAParams->LENSLETGRID, 1, g_AOSACAParams->LENSLETGRID);
	
	delete [] x, x = NULL;
	delete [] y, y = NULL;
	delete [] ones, ones = NULL;
	
	xcenterpoint = (g_AOSACAParams->PUPIL_CENTER).x;
	ycenterpoint = (g_AOSACAParams->PUPIL_CENTER).y;
	//compute reference centroids (searchbox_center(s))
	double pixelradius = (pupil_dia/2.)*g_AOSACAParams->MAGNIFICATION/g_AOSACAParams->MICRONS_PER_PIXEL;
	double *dSearch_array, *X2, *Y2;
	
	dSearch_array = new double[g_AOSACAParams->LENSLETGRID*g_AOSACAParams->LENSLETGRID];
	memset(dSearch_array, 0, g_AOSACAParams->LENSLETGRID*g_AOSACAParams->LENSLETGRID*sizeof(double));
	X2 = new double[g_AOSACAParams->LENSLETGRID*g_AOSACAParams->LENSLETGRID];
	memset(X2, 0, g_AOSACAParams->LENSLETGRID*g_AOSACAParams->LENSLETGRID*sizeof(double));
	Y2 = new double[g_AOSACAParams->LENSLETGRID*g_AOSACAParams->LENSLETGRID];	
	memset(Y2, 0, g_AOSACAParams->LENSLETGRID*g_AOSACAParams->LENSLETGRID*sizeof(double));
	VDx_square( X2, X, g_AOSACAParams->LENSLETGRID*g_AOSACAParams->LENSLETGRID, 1.0, - xcenterpoint );
	VDx_square( Y2, Y, g_AOSACAParams->LENSLETGRID*g_AOSACAParams->LENSLETGRID, 1.0, - ycenterpoint );
	VD_addV( dSearch_array, X2, Y2, g_AOSACAParams->LENSLETGRID*g_AOSACAParams->LENSLETGRID );
	VD_cmp_leC( dSearch_array, dSearch_array, g_AOSACAParams->LENSLETGRID*g_AOSACAParams->LENSLETGRID, pow(pixelradius,2));
	m_nTotalCentroids = (short)VD_sum(dSearch_array, g_AOSACAParams->LENSLETGRID*g_AOSACAParams->LENSLETGRID);
	VD_roundtoUS(m_usSearch_array, dSearch_array, g_AOSACAParams->LENSLETGRID*g_AOSACAParams->LENSLETGRID);
	delete [] X, X=NULL;
	delete [] Y, Y=NULL;
	delete [] dSearch_array, dSearch_array=NULL;
	delete [] X2, X2=NULL;
	delete [] Y2, Y2=NULL;
	UnInitialize_Matrices();
	Initialize_Matrices();	
	if (m_centroid_matrix != NULL) delete m_centroid_matrix;
	m_centroid_matrix = new CMasterCentroid(m_nTotalCentroids);
	for (short indexx=0; indexx<g_AOSACAParams->LENSLETGRID; indexx++)
	{
		for (short indexy = 0; indexy<g_AOSACAParams->LENSLETGRID; indexy++)
		{
			m_bWFSMask[indexy*g_AOSACAParams->LENSLETGRID+indexx] = m_usSearch_array[indexy*g_AOSACAParams->LENSLETGRID+indexx];  //added by Jim
			
			if (m_usSearch_array[indexy*g_AOSACAParams->LENSLETGRID+indexx] == 1)
			{ 
				m_nWFS_index[indexy+g_AOSACAParams->LENSLETGRID*indexx]=m_centroid_matrix->m_sFound_cent_count;  //added by Jim
				m_centroid_matrix->m_dCentroidV[m_centroid_matrix->m_sFound_cent_count] = m_centroid_matrix->m_dRef_centersV[m_centroid_matrix->m_sFound_cent_count] = m_dBox_center[indexx<<1];
				m_centroid_matrix->m_dCentroidV[m_centroid_matrix->m_sFound_cent_count+m_nTotalCentroids] = m_centroid_matrix->m_dRef_centersV[m_centroid_matrix->m_sFound_cent_count+m_nTotalCentroids] = m_dBox_center[(indexy << 1) + 1];
				m_centroid_matrix->m_bFound[m_centroid_matrix->m_sFound_cent_count] = m_centroid_matrix->m_bUse_centroid[m_centroid_matrix->m_sFound_cent_count] = true;
				m_centroid_matrix->m_dAverageintensity[m_centroid_matrix->m_sFound_cent_count] = m_centroid_matrix->m_sPeakintensity[m_centroid_matrix->m_sFound_cent_count] = 0;
				//added by Jim
				m_dWFS_Lens_Position_mm[m_centroid_matrix->m_sFound_cent_count] = sqrt(double((indexy - (g_AOSACAParams->LENSLETGRID-1)/2) * (indexy - (g_AOSACAParams->LENSLETGRID-1)/2) + (indexx - (g_AOSACAParams->LENSLETGRID-1)/2) * (indexx - (g_AOSACAParams->LENSLETGRID-1)/2)))*g_AOSACAParams->LENSLET_DIAMETER_MICRONS/1000;
				m_sGrid_array[indexy*g_AOSACAParams->LENSLETGRID+indexx] = m_centroid_matrix->m_sFound_cent_count;	//temporary variable for Wolf's WFS camera, must be removed once the camera is updated
				if (m_dBox_center[indexx<<1] == (g_AOSACAParams->PUPIL_CENTER).x && m_dBox_center[(indexy << 1) + 1] == (g_AOSACAParams->PUPIL_CENTER).y)
					m_centroid_matrix->m_sGeo_cent_ind = m_centroid_matrix->m_sFound_cent_count;
				m_centroid_matrix->m_sFound_cent_count++;				
			}
		}
	}
	m_centroid_matrix->m_sUse_cent_count = m_centroid_matrix->m_sFound_cent_count;
	m_bMinCent = true;
	std::ofstream f("wfs_mask.txt");
	for (int j = 0; j < g_AOSACAParams->LENSLETGRID; ++j)
		for (int i = 0; i < g_AOSACAParams->LENSLETGRID; ++i)
			f << m_usSearch_array[j * g_AOSACAParams->LENSLETGRID + i] << std::endl;
}

//added by Francesco 2016
void CCentroid::Make_Search_Array_Act(float pupil_dia)
{
	double xcenterpoint, ycenterpoint;
	double *x, *y, *X, *Y, actPitch;
	x = new double[g_AOSACAParams->DMGRID];
	memset(x, 0, g_AOSACAParams->DMGRID * sizeof(double));
	y = new double[g_AOSACAParams->DMGRID];
	memset(y, 0, g_AOSACAParams->DMGRID * sizeof(double));
	X = new double[g_AOSACAParams->DMGRID*g_AOSACAParams->DMGRID];
	memset(X, 0, g_AOSACAParams->DMGRID*g_AOSACAParams->DMGRID * sizeof(double));
	Y = new double[g_AOSACAParams->DMGRID*g_AOSACAParams->DMGRID];
	memset(Y, 0, g_AOSACAParams->DMGRID*g_AOSACAParams->DMGRID * sizeof(double));
	actPitch = 1500; // Hard coded, actuator pitch = 1500 um for Alpao 15-97 actuator DM
	xcenterpoint = (g_AOSACAParams->DMGRID) / double(2)*actPitch;
	ycenterpoint = xcenterpoint;
	short index;
	for (index = 0; index < g_AOSACAParams->DMGRID; index++)
	{
		x[index] = actPitch / 2 + index*actPitch;
		y[index] = actPitch / 2 + index*actPitch;
	}

	//Mesh grid
	double *ones;
	ones = new double[g_AOSACAParams->DMGRID];
	memset(ones, 0, g_AOSACAParams->DMGRID * sizeof(double));
	VD_equC(ones, g_AOSACAParams->DMGRID, 1.0);
	MD_mulM(&X, &ones, &x, g_AOSACAParams->DMGRID, 1, g_AOSACAParams->DMGRID);
	MD_mulMT(&Y, &y, &ones, g_AOSACAParams->DMGRID, 1, g_AOSACAParams->DMGRID);
	delete[] x, x = NULL;
	delete[] y, y = NULL;
	delete[] ones, ones = NULL;
	double pupil_rad = pupil_dia / 2.0 * DM_BEAM_DIAMETER_MICRONS / g_AOSACAParams->PUPIL_FIT_SIZE_MICRONS;	// on the DM
	double *X2, *Y2;
	X2 = new double[g_AOSACAParams->DMGRID*g_AOSACAParams->DMGRID];
	memset(X2, 0, g_AOSACAParams->DMGRID*g_AOSACAParams->DMGRID * sizeof(double));
	Y2 = new double[g_AOSACAParams->DMGRID*g_AOSACAParams->DMGRID];
	memset(Y2, 0, g_AOSACAParams->DMGRID*g_AOSACAParams->DMGRID * sizeof(double));
	VDx_square(X2, X, g_AOSACAParams->DMGRID*g_AOSACAParams->DMGRID, 1.0, -xcenterpoint);
	VDx_square(Y2, Y, g_AOSACAParams->DMGRID*g_AOSACAParams->DMGRID, 1.0, -ycenterpoint);
	VD_addV(m_dAct_Positions_um_squared, X2, Y2, g_AOSACAParams->DMGRID*g_AOSACAParams->DMGRID);
	VD_cmp_leC(m_dActMaskFull, m_dAct_Positions_um_squared, g_AOSACAParams->DMGRID*g_AOSACAParams->DMGRID, pow(1.25*pupil_rad, 2));
	delete[] X, X = NULL;
	delete[] Y, Y = NULL;
	delete[] X2, X2 = NULL;
	delete[] Y2, Y2 = NULL;
}
//end

int CCentroid::get_NormalizedCenters(double *normalizedgridV, double pupil_dia)
{
	double scalefactor = (pupil_dia/2.)*g_AOSACAParams->MAGNIFICATION/g_AOSACAParams->MICRONS_PER_PIXEL;
	memcpy(normalizedgridV, m_centroid_matrix->m_dRef_centersV, (m_nTotalCentroids<<1)*sizeof(double));
	VD_subvector_subC(normalizedgridV, m_nTotalCentroids, 1, m_centroid_matrix->m_dRef_centersV[m_centroid_matrix->m_sGeo_cent_ind]);
	VD_subvector_subC(&normalizedgridV[m_nTotalCentroids], m_nTotalCentroids, 1, m_centroid_matrix->m_dRef_centersV[m_centroid_matrix->m_sGeo_cent_ind+m_nTotalCentroids]);
	VD_divC(normalizedgridV, normalizedgridV, m_nTotalCentroids<<1, scalefactor);
	VD_subvector_mulC( &normalizedgridV[m_nTotalCentroids], m_nTotalCentroids, 1, -1.);	
	return m_nTotalCentroids;
}

bool CCentroid::LocateAllCentroid(unsigned char *imgbuf)
{
	m_centroid_matrix->m_sFound_cent_count = 0;
	// go through all centroids locations to determine current centroid
	for (short index = 0; index<m_nTotalCentroids; index++)
	{
		if (m_centroid_matrix->m_bUse_centroid[index])
		{
			//find centroid in that box
			if (find_centroid(index,imgbuf))
				m_centroid_matrix->m_sFound_cent_count++;
		}
		else
			m_centroid_matrix->m_bFound[index]=0;  //added by Jim
	}
	return (m_bMinCent = (m_centroid_matrix->m_sFound_cent_count >= m_sMinCent));
}

void CCentroid::LocateOneCentroid(unsigned char *imgbuf, short index)
{		
	if (m_centroid_matrix->m_bUse_centroid[index])
	{
		find_centroid(index, imgbuf);
		m_centroid_matrix->m_sUse_cent_count++;
	}
	else
	{
		m_centroid_matrix->m_bFound[index] = 0; // if there is a centroid found, then turn it off
		m_centroid_matrix->m_sUse_cent_count--;
	}
}

//**********************************************************************************************************
//Set_Master_Centroid now copies single MASTERCENTROID item to m_centroid_matrix array
//Allows access to m_centroid_matrix via function instead of extern global
void CCentroid::Reset_Master_Centroid()
//Note, if reset, use internal init value, otherwise use passed x and y value
//for the first time set it to the ideal reference array
{
	short index;
	double xcenterpoint, ycenterpoint, xstart, ystart;

	double spacing = (g_AOSACAParams->LENSLET_DIAMETER_MICRONS/g_AOSACAParams->MICRONS_PER_PIXEL);

	xcenterpoint = (g_AOSACAParams->PUPIL_CENTER).x;
	ycenterpoint = (g_AOSACAParams->PUPIL_CENTER).y;

	xstart = xcenterpoint - ((g_AOSACAParams->LENSLETGRID-1)>>1)*spacing;
	ystart = ycenterpoint - ((g_AOSACAParams->LENSLETGRID-1)>>1)*spacing;
		
	double shiftval;
	for (index=0; index<g_AOSACAParams->LENSLETGRID; index++)
	{
		shiftval = (index*spacing);
		m_dBox_center[index<<1] = xstart + shiftval;
		m_dBox_center[(index<<1)+1] = ystart + shiftval;
	}
}

//**********************************************************************************************************

short CCentroid::Add_Delete_Centroid(double x, double y)
{
	short index, id=-1;
	double xleftlim,xrightlim,ytoplim,ybotlim;

	//Returning a number that signifies that the right mouse button was not clicked in a box
	for (index = 0;index<m_nTotalCentroids;index++)
	{
		xleftlim=(m_centroid_matrix->m_dRef_centersV[index] - g_AOSACAParams->SEARCHBOX_SIZE/2);
		xrightlim=(m_centroid_matrix->m_dRef_centersV[index] + g_AOSACAParams->SEARCHBOX_SIZE/2);
		ytoplim=(m_centroid_matrix->m_dRef_centersV[index+m_nTotalCentroids] - g_AOSACAParams->SEARCHBOX_SIZE/2);
		ybotlim=(m_centroid_matrix->m_dRef_centersV[index+m_nTotalCentroids] + g_AOSACAParams->SEARCHBOX_SIZE/2);
		if (x >= xleftlim && x <= xrightlim && y >= ytoplim && y <= ybotlim)
		{
			m_centroid_matrix->m_bUse_centroid[index] = !m_centroid_matrix->m_bUse_centroid[index];
			id = index;
		}
	}
	if(id > -1)
		return true;	// ok
	else
		return false;	// out of range
}
				

//**********************************************************************************************************

void CCentroid::Estimate_Center(bool reset_user_center)
{
	double dist, dist_prev;
	short index;
	CDPoint center;
	short Geo_ind = m_centroid_matrix->m_sGeo_cent_ind;

	dist_prev = sqrt(pow(((g_AOSACAParams->PUPIL_CENTER).x - m_centroid_matrix->m_dCentroidV[0]),2)+
							pow(((g_AOSACAParams->PUPIL_CENTER).y - m_centroid_matrix->m_dCentroidV[m_nTotalCentroids]),2));
	for (index=0; index<m_nTotalCentroids; index++)
	{
		if (m_centroid_matrix->m_bFound[index])
		{
			/////////////////// Only for AOLSO VI /////////////////////temporary for Wolf's WFS camera, must be removed once the camera is updated
			if (index == m_centroid_matrix->m_sGeo_cent_ind) //find the real geo center using centroid of a polygon algorithm
				for (short indexx=0; indexx<g_AOSACAParams->LENSLETGRID; indexx++)
					for (short indexy=0; indexy<g_AOSACAParams->LENSLETGRID; indexy++)
						if (m_sGrid_array[indexy*g_AOSACAParams->LENSLETGRID+indexx] == index)
						{
							center = compute2DPolygonCentroid(indexx, indexy);
							m_centroid_matrix->m_dCentroidV[index] = center.x;
							m_centroid_matrix->m_dCentroidV[index+m_nTotalCentroids] = center.y;
						}
			////////////////////////////////
			dist = sqrt(pow(((g_AOSACAParams->PUPIL_CENTER).x - m_centroid_matrix->m_dCentroidV[index]),2)+
				pow(((g_AOSACAParams->PUPIL_CENTER).y - m_centroid_matrix->m_dCentroidV[index+m_nTotalCentroids]),2));
			if (dist <= dist_prev)
			{
				dist_prev = dist;
				Geo_ind = index;				
			}
		}
	}
	m_centroid_matrix->m_sGeo_cent_ind = Geo_ind;
	if (reset_user_center)
	{
		(g_AOSACAParams->PUPIL_CENTER).x = m_centroid_matrix->m_dCentroidV[m_centroid_matrix->m_sGeo_cent_ind];
		(g_AOSACAParams->PUPIL_CENTER).y = m_centroid_matrix->m_dCentroidV[m_centroid_matrix->m_sGeo_cent_ind+m_nTotalCentroids];
		Reset_Master_Centroid();
	}
}

// Centre of gravity of max(I - thr, 0) in a size x size window at (x0, y0)
static bool ThresholdedCoG(const unsigned char *img, int width, int x0, int y0, int size, double thr,
	double &cx, double &cy, double &signal)
{
	double s = 0., sx = 0., sy = 0.;
	for (int y = y0; y < y0 + size; y++)
	{
		const unsigned char *row = img + y * width;
		for (int x = x0; x < x0 + size; x++)
		{
			double v = row[x] - thr;
			if (v > 0.)
			{
				s += v;
				sx += v * x;
				sy += v * y;
			}
		}
	}
	if (s <= 0.)
		return false;
	cx = sx / s;
	cy = sy / s;
	signal = s;
	return true;
}

// Median of v (v is reordered)
static double Median(std::vector<double> &v)
{
	std::nth_element(v.begin(), v.begin() + v.size() / 2, v.end());
	return v[v.size() / 2];
}

// Thresholded centre of gravity (CENTROID_METHOD = 1):
// 1. ROI of SEARCHBOX_SIZE around the reference position
// 2. background (median) and noise (MAD) from the ROI border pixels, peak in the ROI
// 3. spot found if peak - background > SPOT_MIN_SNR * noise (and > SPOT_MIN_CONTRAST counts)
// 4. threshold = background + THRESHOLD_PERCENT % of (peak - background)
// 5. centre of gravity of max(I - threshold, 0) in the ROI, then once more in a window of the same
//    size centred on that result, which removes the bias of a spot cut by the ROI edge
// 6. the centroid must lie inside the ROI
bool CCentroid::find_centroid_rel(int boxindex, unsigned char *imgbuf)
{
	static const double SPOT_MIN_SNR = 5.;
	static const double SPOT_MIN_CONTRAST = 5.;	// counts, for images with almost no noise (background subtracted)
	const int width = g_AOSACAParams->IMAGE_WIDTH_PIX, height = g_AOSACAParams->IMAGE_HEIGHT_PIX;
	const int size = g_AOSACAParams->SEARCHBOX_SIZE;
	const double refx = m_centroid_matrix->m_dRef_centersV[boxindex];
	const double refy = m_centroid_matrix->m_dRef_centersV[boxindex + m_nTotalCentroids];
	m_centroid_matrix->m_bFound[boxindex] = false;

	int x0 = (int)floor(refx - size / 2. + 0.5), y0 = (int)floor(refy - size / 2. + 0.5);
	if (x0 < 0 || y0 < 0 || x0 + size > width || y0 + size > height)
		return false;

	int peak = 0;
	m_vBorder.clear();
	for (int y = y0; y < y0 + size; y++)
	{
		const unsigned char *row = imgbuf + y * width;
		for (int x = x0; x < x0 + size; x++)
		{
			peak = max(peak, (int)row[x]);
			if (y == y0 || y == y0 + size - 1 || x == x0 || x == x0 + size - 1)
				m_vBorder.push_back(row[x]);
		}
	}
	double background = Median(m_vBorder);
	for (size_t i = 0; i < m_vBorder.size(); i++)
		m_vBorder[i] = fabs(m_vBorder[i] - background);
	double noise = 1.4826 * Median(m_vBorder);	// MAD -> standard deviation
	if (peak - background <= max(SPOT_MIN_SNR * noise, SPOT_MIN_CONTRAST))
		return false;
	double threshold = background + g_AOSACAParams->THRESHOLD_PERCENT / 100. * (peak - background);

	double cx, cy, signal;
	if (!ThresholdedCoG(imgbuf, width, x0, y0, size, threshold, cx, cy, signal))
		return false;
	x0 = min(max((int)floor(cx - size / 2. + 0.5), 0), width - size);
	y0 = min(max((int)floor(cy - size / 2. + 0.5), 0), height - size);
	if (!ThresholdedCoG(imgbuf, width, x0, y0, size, threshold, cx, cy, signal))
		return false;
	if (fabs(cx - refx) > size / 2. || fabs(cy - refy) > size / 2.)
		return false;

	m_centroid_matrix->m_dCentroidV[boxindex] = cx;
	m_centroid_matrix->m_dCentroidV[boxindex + m_nTotalCentroids] = cy;
	m_centroid_matrix->m_dAverageintensity[boxindex] = signal / (size * size);
	m_centroid_matrix->m_sPeakintensity[boxindex] = (unsigned short)peak;
	m_centroid_matrix->m_bFound[boxindex] = true;
	return true;
}

bool CCentroid::find_centroid(int boxindex,unsigned char *imgbuf)
{
	if (g_AOSACAParams->CENTROID_METHOD == 1)
		return find_centroid_rel(boxindex, imgbuf);

	CDPoint center;
	short lengthx, lengthy;
	unsigned short peakint; 
	double avgint;
//	int width,height;
	double xleftlim,xrightlim,ytoplim,ybotlim;	
	
	lengthx = lengthy = g_AOSACAParams->SEARCHBOX_SIZE;
	center.x = m_centroid_matrix->m_dRef_centersV[boxindex];//.x;// set initial best guess for x centroid
	center.y = m_centroid_matrix->m_dRef_centersV[boxindex+m_nTotalCentroids];//.y;// set initial best guess for y centroid

//	width=CentDispRect.right-CentDispRect.left-14; // Setting the width for centroids = 500
//	height=CentDispRect.bottom-CentDispRect.top-14; // Setting the height for centroids = 500
	if(center.x < 0 || center.y < 0	|| center.x > g_AOSACAParams->IMAGE_HEIGHT_PIX || center.y > g_AOSACAParams->IMAGE_WIDTH_PIX); 
	else
	{
		//if (m_centroid_matrix->m_sGeo_cent_ind == boxindex) // IGNORE CENTER (FOR WOLF'S WFS)
		//{
		//	m_centroid_matrix->m_bFound[boxindex] = true;
		//	return (m_centroid_matrix->m_bFound[boxindex]);
		//}
		m_centroid_matrix->m_bFound[boxindex] = false;
		if (max_in_box(&center, g_AOSACAParams->SEARCHBOX_SIZE, g_AOSACAParams->SEARCHBOX_SIZE, imgbuf, &peakint))
		{
			centroid_of_max(&center,g_AOSACAParams->CENT_MAX_PASS1,g_AOSACAParams->CENT_MAX_PASS1, imgbuf, false);
			centroid_of_max(&center,g_AOSACAParams->CENT_MAX_PASS2,g_AOSACAParams->CENT_MAX_PASS2, imgbuf, false);
			avgint = centroid_of_max(&center,g_AOSACAParams->CENT_MAX_PASS3,g_AOSACAParams->CENT_MAX_PASS3, imgbuf, true);		
    
			// If centroid is found outside of the search box or less than threshold then indicate
			// that the Centroid has not been found
			xleftlim=(m_centroid_matrix->m_dRef_centersV[boxindex] - g_AOSACAParams->SEARCHBOX_SIZE/2);
			xrightlim=(m_centroid_matrix->m_dRef_centersV[boxindex] + g_AOSACAParams->SEARCHBOX_SIZE/2);
			ytoplim=(m_centroid_matrix->m_dRef_centersV[boxindex+m_nTotalCentroids] - g_AOSACAParams->SEARCHBOX_SIZE/2);
			ybotlim=(m_centroid_matrix->m_dRef_centersV[boxindex+m_nTotalCentroids] + g_AOSACAParams->SEARCHBOX_SIZE/2);
			if (center.x > xleftlim || center.x < xrightlim
   				|| center.y > ytoplim || center.y < ybotlim)//found centroid above threshold
			{// great!! then change all values for that index
				m_centroid_matrix->m_dCentroidV[boxindex] = center.x; // update x centroid location with exact centroid
				m_centroid_matrix->m_dCentroidV[boxindex+m_nTotalCentroids] = center.y; // update y centroid location with exact centroid
				m_centroid_matrix->m_bFound[boxindex] = true; // indicate that the centroid has been found
				m_centroid_matrix->m_dAverageintensity[boxindex] = avgint;
				m_centroid_matrix->m_sPeakintensity[boxindex] = peakint;
			}
		}
	}
	return (m_centroid_matrix->m_bFound[boxindex]);
}

//**********************************************************************************************************

// Inside the box centered at the input point pcenter,
// find a point with the max intensity, and record
// the resulted point in pcenter to return back.
bool CCentroid::max_in_box(CDPoint *pcenter, short lengthx, short lengthy, 
							unsigned char *imgbuf, unsigned short *peak)
{
	unsigned char *ptr;
	unsigned long xx, yy;
	unsigned long m;//array offsets are longs
	short x_start, y_start, x_end, y_end;
	short i, j;
	unsigned short max, intensity;
	double xc, yc;
	short n = 0;
	bool status = false;

	ptr = imgbuf;

	xc = pcenter->x;
	yc = pcenter->y;

	xx = (unsigned long)g_AOSACAParams->IMAGE_WIDTH_PIX;
	yy = (unsigned long)g_AOSACAParams->IMAGE_HEIGHT_PIX;
	x_start = (int) (xc - lengthx / 2);
	y_start = (int) (yc - lengthy / 2);
	x_end = (int) (xc + lengthx / 2);
	y_end = (int) (yc + lengthy / 2);

	xc = 0;
	yc = 0;
	max = 0;
	
	for (j = y_start; j <= y_end; j++) 
	{
		m = (long) ((j - 1) * xx + x_start);
		ptr = imgbuf + m;

		for (i = x_start; i <= x_end; i++) 
		{
			intensity = (short) *(ptr);
			if (intensity > g_AOSACAParams->THRESHOLD)
			{
				if (intensity > max) 
				{
					max = intensity;
					xc = i;
					yc = j;
				}
				n = n + 1;
			}

			ptr++;
		}
	}
	
	if (n > 5)
	{
		pcenter->x = xc;
		pcenter->y = yc;
		peak = &max;
		status = true;
	}

	return status;
}

//**********************************************************************************************************
// Inside the box centered at the input point pcenter,
// do some average to decide another point, and record
// the resulted point in pcenter to return back.
double CCentroid::centroid_of_max(CDPoint *pcenter, short lengthx, short lengthy, 
								  unsigned char *imgbuf, bool retVariance)
{
	unsigned char *ptr;
	unsigned long xx, yy;
	unsigned long m; //array offsets are long
	short	x_start, y_start, x_end, y_end;
	long	tempx=0, tempy=0, temp=0;
	short	j;
	short	i;
	short intensity;
	double tempsquared;
	double xc, yc;
	
	xc = pcenter->x;
	yc = pcenter->y;

	ptr = imgbuf;
	
	xx = (unsigned long)g_AOSACAParams->IMAGE_WIDTH_PIX;
	yy = (unsigned long)g_AOSACAParams->IMAGE_HEIGHT_PIX;

	x_start = (int) (xc - lengthx / 2);
	y_start = (int) (yc - lengthy / 2);
	x_end = (int) (xc + lengthx / 2);
	y_end = (int) (yc + lengthy / 2);

	tempx = 0;
	tempy = 0;
	temp = 0;
	tempsquared = 0;
	
	for (j = y_start; j <= y_end; j++) 
	{
		m = (long) ((j - 1) * xx + x_start);
		ptr = imgbuf + m;
		for (i = x_start; i <= x_end; i++)
		{
			if ((intensity = (short) (*ptr)) > 20) 
			{				
				tempx += (long) i * (long) intensity;
				tempy += (long) j * (long) intensity;
				temp += intensity;
			}
			ptr++;
		}
	}
	
	if(tempx && tempy && temp)
	{
		pcenter->x = (double) tempx / temp;
		pcenter->y = (double) tempy / temp;
	}

	return (temp/((1+(double)lengthy)*(1+(double)lengthx)));
}

//*************************************************************************************************

void CCentroid::Draw_GeoCenter(CWnd *hCentroidDisplayArea)
{
/*	CDC *cdc;

	short geo_ind, geo_ind_right, geo_ind_under;
	geo_ind = m_centroid_matrix->m_sGeo_cent_ind;
	index = (indexx+1)*g_AOSACAParams->LENSLETGRID + indexy;
	Centright = m_centroid_matrix[index];
	index = indexx*g_AOSACAParams->LENSLETGRID + (indexy+1);
	Centunder = m_centroid_matrix[index];
	
	short x,y;
	x = short((long)Cent.x + (long)(fmod(m_geocenter.x,(double)indexx)*(double)(Centright.x - Cent.x)));
	y = short((long)Cent.y + (long)(fmod(m_geocenter.y,(double)indexy)*(double)(Centunder.y - Cent.y)));


	cdc=hCentroidDisplayArea->GetDC();
	
	for (int xx=x-1;xx<=x+1;xx++)
		for (int yy=y-1;yy<=y+1;yy++)
			cdc->SetPixelV(xx, yy, RGB(255,255,0));//Yellow square
	
	cdc->SetPixelV(x, y-2, RGB(255,255,0));//Yellow
	cdc->SetPixelV(x, y+2, RGB(255,255,0));
	cdc->SetPixelV(x-2, y, RGB(255,255,0));
	cdc->SetPixelV(x+2, y, RGB(255,255,0));

	cdc->SetPixelV(x, y-3, RGB(0,255,0));//Green
	cdc->SetPixelV(x, y+3, RGB(0,255,0));
	cdc->SetPixelV(x-3, y, RGB(0,255,0));
	cdc->SetPixelV(x+3, y, RGB(0,255,0));
	
	hCentroidDisplayArea->ReleaseDC(cdc);*/
}

//**********************************************************************************************************
CString CCentroid::SaveCentroidTextFile(CString centtextfile)
{
	CString cstrStatus;
	CString cstrFileContents;
	CFile centFile;
	CFileException centFileError;
	BOOL centFileOK;
	CString cstrTemp;

	centFileOK=centFile.Open(centtextfile,CFile::modeCreate | CFile::modeWrite | CFile::shareDenyWrite,
		&centFileError);
	if (centFileOK) {
		
		cstrFileContents="indexx\tindexy\txcent\tycent\n";
		for (short index = 0;index<m_nTotalCentroids;index++)
		{			
			if (m_centroid_matrix->m_bFound[index])
			{
			/*	cstrTemp.Format("%d\t%d\t%f\t%f\n", indexx,indexy, 
					m_centroid_matrix[index].x, m_centroid_matrix[index].y);
				cstrFileContents+=cstrTemp;*/
			}
		}
		centFile.Write(cstrFileContents,cstrFileContents.GetLength());
		centFile.Close();
		cstrStatus=centtextfile;
	}
	else
	{
		cstrStatus.Format(_T("Error. Failed to save centroids information: %d"),centFileError.m_cause);
	}
	return cstrStatus;

}//**********************************************************************************************************

bool CCentroid::SavePmat()
{
	FILE* fp = nullptr;
	CString filename;
	bool status = true;

	// save standard Poke Matrix
	filename = g_AOSACAParams->UtilsPath(_T("P_mat") + g_AOSACAParams->SetupSuffix() + _T(".txt"));
	_tfopen_s(&fp, filename, _T("w"));
	if (fp)
	{
		MD_write(fp, &m_dPmat, m_nTotalCentroids << 1, g_AOSACAParams->NUMACTS);
		fclose(fp);
	}
	else
	{
		CString msg;
		msg.Format(_T("Cannot open %s for writing. Check folder permissions!"), (LPCTSTR)filename);
		AfxMessageBox(msg, MB_OK | MB_ICONERROR | MB_TOPMOST | MB_SETFOREGROUND);
		status = false;
	}

	// save zernike Poke Matrix
	filename = g_AOSACAParams->UtilsPath(_T("P_mat_Zernike") + g_AOSACAParams->SetupSuffix() + _T(".txt"));
	_tfopen_s(&fp, filename, _T("w"));
	if (fp)
	{
		MD_write(fp, &m_dPmat_Zernike, MAX_TERM_NUMBER, g_AOSACAParams->NUMACTS);
		fclose(fp);
	}
	else
	{
		CString msg;
		msg.Format(_T("Cannot open %s for writing. Check folder permissions!"), (LPCTSTR)filename);
		AfxMessageBox(msg, MB_OK | MB_ICONERROR | MB_TOPMOST | MB_SETFOREGROUND);
		status = false;
	}

	if (status)
		g_AOSACAParams->g_bNewPmat = false;
	return status;
}

// Asks the user whether to save a newly generated, not yet saved poke matrix.
// If not saved, g_bNewPmat stays set and the user is asked again when closing.
void CCentroid::AskSaveNewPmat()
{
	if (!g_AOSACAParams->g_bNewPmat)
		return;
	g_AOSACAParams->g_stAppErrBuff.Format(_T("Save newly generated poke matrix?\n\nThis overwrites\n%s"),
		(LPCTSTR)g_AOSACAParams->UtilsPath(_T("P_mat") + g_AOSACAParams->SetupSuffix() + _T(".txt")));
	if (g_AOSACAParams->ShowError(MB_ICONQUESTION) == IDYES)
		SavePmat();
}

void CCentroid::set_Pmat(double *src)
{
	memset(m_dPmat, 0, (m_nTotalCentroids<<1)*(g_AOSACAParams->NUMACTS)*sizeof(double));
	MD_transpose(&m_dPmat, &src, m_nTotalCentroids<<1, (g_AOSACAParams->NUMACTS));
	Generate_PTPmat();
}



void CCentroid::CalcSlopes(double *dest, bool process)
{
	short size = m_nTotalCentroids<<1;	
	double *tempPhi;
	tempPhi = new double[size];
	memset(tempPhi, 0, (size)*sizeof(double)); 
	VD_subV(tempPhi, m_centroid_matrix->m_dCentroidV, m_centroid_matrix->m_dRef_centersV, size);
	//Remove_Rotation(tempPhi);  //added by Jim
	//////////////////////////
	Remove_BadSpots(tempPhi);  //set the value of the missing spots 0 //added by Jim

	///////////added by Jim
	//For wavefront computation by Southwell (Zernike free)
	memcpy(m_dXYSlopeV, tempPhi, size*sizeof(double));
	VD_mulC(m_dXYSlopeV, m_dXYSlopeV, size, g_AOSACAParams->MICRONS_PER_PIXEL/g_AOSACAParams->LENSLET_FOCAL_LENGTH_MICRONS);



	Remove_TipTilt(m_dXYSlopeV); //remove tip/tilt	
	VD_mulC(m_dXYSlopeV, m_dXYSlopeV, (size), (g_AOSACAParams->MAGNIFICATION));
	VD_subV(m_dXYSlopeV, m_dXYSlopeV, m_dRefPhiV, size);	
	VD_mulC(m_dXYSlopeV, m_dXYSlopeV, (size), 1/(g_AOSACAParams->MAGNIFICATION));

	//	VD_subvector_subC( m_dXYSlopeV, size, 1, VD_mean(m_dXYSlopeV, size));	//tilt removal
	//	VD_subvector_subC( &m_dXYSlopeV[size], size, 1, VD_mean(&m_dXYSlopeV[size], size));//tip removal
	//END Southwell	


	//For zernike coeffs computation
	memcpy(&m_dPhiV[1], tempPhi, size*sizeof(double));
//	VD_subvector(&m_dPhiV[1], size, tempPhi, 1);							//For zernike coeffs computation
	VD_subvector_mulC( &m_dPhiV[1], size>>1, 1, -1.);						//For zernike coeffs computation
	VD_mulC(m_dPhiV, m_dPhiV, (size)+1, (g_AOSACAParams->MAGNIFICATION*g_AOSACAParams->MICRONS_PER_PIXEL)/g_AOSACAParams->LENSLET_FOCAL_LENGTH_MICRONS);	//For zernike coeffs computation	
	//END //For zernike coeffs computation//


	if (process)
	{
		Remove_TipTilt(tempPhi); //remove tip/tilt  //added by Jim
		//	VD_subvector_subC( tempPhi, size, 1, VD_mean(tempPhi, size));			//tilt removal
		//	VD_subvector_subC( &tempPhi[size], size, 1, VD_mean(&tempPhi[size], size));//tip removal
		VD_mulC(tempPhi, tempPhi, size, (g_AOSACAParams->MAGNIFICATION*g_AOSACAParams->MICRONS_PER_PIXEL)/g_AOSACAParams->LENSLET_FOCAL_LENGTH_MICRONS);
		if (dest != NULL)													//Poke matrix generation
			memcpy(dest, tempPhi, size*sizeof(double));									
		else																//Closeloop	
		{
			////////////added by Jim
			if(m_bRenewPmat)//generate new constructor
			{	
				memcpy(m_dPmat_new, m_dPmat, (g_AOSACAParams->NUMACTS)*(m_nTotalCentroids)*sizeof(double));
				Update_Pmat();
				Generate_Reconstructor_New();			
			}
			////////////////////			
			VD_subV(tempPhi, m_dRefPhiV, tempPhi, size);					//induce static abberations		//can be used for true rms	//negative feedback:m_dRefPhiV - tempPhi	
			//	VD_subvector_subC( tempPhi, size, 1, VD_mean(tempPhi, size));	//tilt removal
			//	VD_subvector_subC( &tempPhi[size], size, 1, VD_mean(&tempPhi[size], size));//tip removal
			Remove_TipTilt(tempPhi); //remove tip/tilt //added by Jim
			Remove_ZernikeModes(tempPhi);
			Remove_BadSpots(tempPhi);  //set the value of the missing spots 0  //added by Jim
			MD_mulV( m_dErrV, &m_dReconM, tempPhi, (g_AOSACAParams->NUMACTS), size );			//Closedloop computation

		}

	}
	delete [] tempPhi, tempPhi=NULL;
}

void CCentroid::SetZernikeBias(int k, double value_um)
{
	if (k < 1 || k > MAX_TERM_NUMBER)
		return;

	// Store user bias in microns
	m_dUserZernike[k] = value_um;

	// Recompute reference slopes
	Initialize_Phi();
}


bool CCentroid::Initialize_Phi()
{
	double* temp_dZAbber = new double[MAX_TERM_NUMBER + 1];

	memcpy(temp_dZAbber, m_dZAbber,
		(MAX_TERM_NUMBER + 1) * sizeof(double));

	// add user bias
	for (int k = 1; k <= MAX_TERM_NUMBER; ++k)
		temp_dZAbber[k] += m_dUserZernike[k];

	const double scale = 2.0 / g_AOSACAParams->PUPIL_FIT_SIZE_MICRONS;

	VD_mulC(temp_dZAbber, temp_dZAbber,
		MAX_TERM_NUMBER + 1, scale);

	MD_mulV(m_dRefPhiV, &m_dZM,
		temp_dZAbber,
		m_nTotalCentroids << 1,
		MAX_TERM_NUMBER + 1);

	memset(m_dErrV, 0,
		g_AOSACAParams->NUMACTS * sizeof(double));

	delete[] temp_dZAbber;
	return true;
}

void CCentroid::Remove_ZernikeModes(double* slope)
{
	const int nSlopes = m_nTotalCentroids << 1;

	for (int k = 1; k <= MAX_TERM_NUMBER; ++k)
	{
		if (!m_bDisableZernike[k])
			continue;

		double num = 0.0;
		double den = 0.0;

		for (int i = 0; i < nSlopes; ++i)
		{
			const double z = m_dZM[i * (MAX_TERM_NUMBER + 1) + k];
			num += z * slope[i];
			den += z * z;
		}

		if (den > 0.0)
		{
			const double a = num / den;

			for (int i = 0; i < nSlopes; ++i)
				slope[i] -= a * m_dZM[i * (MAX_TERM_NUMBER + 1) + k];
		}
	}
}

bool CCentroid::HasUserZernike() const
{
	for (int k = 1; k <= MAX_TERM_NUMBER; ++k)
		if (m_dUserZernike[k] != 0.0)
			return true;
	return false;
}

const double* CCentroid::get_UserZernike() const
{
	return m_dUserZernike;
}


bool CCentroid::FetchSlopeVector(double *dest, bool *found)
{
	memcpy(dest, m_centroid_matrix->m_dCentroidV, (m_nTotalCentroids<<1)*sizeof(double));
	memcpy(found, m_centroid_matrix->m_bFound, m_nTotalCentroids);
	return true;
}

void CCentroid::set_MinCentroids(short count)
{
	m_sMinCent = count;
}

short CCentroid::get_UseCentCount()
{
	return (m_centroid_matrix->m_sUse_cent_count);
}

void CCentroid::get_RefPoints(double *dest)
{
	memcpy(dest, m_centroid_matrix->m_dRef_centersV, (m_nTotalCentroids<<1)*sizeof(double));
}


/////////////////////////////////////////////////
//Zonal 
double CCentroid::Measure_Rotation(double *tempPhi2)
{
	int nx, ny, N;
	N=g_AOSACAParams->LENSLETGRID;
	double temp;
	temp=0;
	int num;
	num=0;
	for (nx=0;nx<(N);nx++)
	{
		for (ny=0;ny<(N-1);ny++)
		{
			if (m_bWFSMask[ny*N+nx] && m_bWFSMask[(ny+1)*N+nx])
			{
				temp=temp+tempPhi2[(m_nWFS_index[ny+1+N*nx])]-tempPhi2[(m_nWFS_index[ny+N*nx])];
				num=num+1;
			}
		}
	}
	if (num!=0)
		temp=temp/num;
	return temp;
}


void CCentroid::Remove_Rotation(double *tempPhi2)
{
	int nx, ny, boxindex, N;
	boxindex=0;
	N=g_AOSACAParams->LENSLETGRID;
	
	double a1, a2;
	a1=0.000038*g_AOSACAParams->LENSLET_FOCAL_LENGTH_MICRONS/g_AOSACAParams->MICRONS_PER_PIXEL;
	a2=-0.000038*g_AOSACAParams->LENSLET_FOCAL_LENGTH_MICRONS/g_AOSACAParams->MICRONS_PER_PIXEL;
	for (nx=0;nx<N;nx++)
	{
		for (ny=0;ny<N;ny++)
		{
			if (m_bWFSMask[ny*N+nx]==1)
			{
				tempPhi2[boxindex]=tempPhi2[boxindex]-a1*(ny-(N>>1));
				tempPhi2[m_nTotalCentroids+boxindex]=tempPhi2[m_nTotalCentroids+boxindex]-a2*(nx-(N>>1));
				boxindex++;
			}
		}
	}

}


void CCentroid::Remove_BadSpots(double *tempPhi3)
//if the spots are not found, the slopes x and y are set 0
{
	for (short boxindex=0;boxindex<m_nTotalCentroids;boxindex++)
	{
		if (m_centroid_matrix->m_bFound[boxindex] == 0)
		{
			tempPhi3[boxindex]=0;
			tempPhi3[m_nTotalCentroids+boxindex]=0;
		}
	}	
}


void CCentroid::Remove_TipTilt(double *tempPhi4)
{
	int boxindex;
	boxindex=0;
	double SlopeX_mean, SlopeY_mean;
	SlopeX_mean=0;
	SlopeY_mean=0;
	
	for (boxindex=0;boxindex<m_nTotalCentroids;boxindex++)
	{
		
		if (m_centroid_matrix->m_bFound[boxindex] == 1 )
		{
			SlopeX_mean=SlopeX_mean+tempPhi4[boxindex];
			SlopeY_mean=SlopeY_mean+tempPhi4[m_nTotalCentroids+boxindex];
		}
	}
	SlopeX_mean=SlopeX_mean/(m_centroid_matrix->m_sFound_cent_count);
	SlopeY_mean=SlopeY_mean/(m_centroid_matrix->m_sFound_cent_count);
	
	for (boxindex=0;boxindex<m_nTotalCentroids;boxindex++)
	{
		if (m_centroid_matrix->m_bFound[boxindex] == 1)
		{
			tempPhi4[boxindex]=tempPhi4[boxindex]-SlopeX_mean;
			tempPhi4[m_nTotalCentroids+boxindex]=tempPhi4[m_nTotalCentroids+boxindex]-SlopeY_mean;
		}
	}

}

void CCentroid::Update_Pmat()
{
	int boxindex, col;
	boxindex=0;
	for (boxindex=0;boxindex<m_nTotalCentroids;boxindex++)
	{
		if (m_centroid_matrix->m_bFound[boxindex] == 0)
		{
			for (col=0; col<(g_AOSACAParams->NUMACTS); col++)
			{
				m_dPmat_new[boxindex*(g_AOSACAParams->NUMACTS)+col]=0;
				m_dPmat_new[(m_nTotalCentroids+boxindex)*(g_AOSACAParams->NUMACTS)+col]=0;
			}				
		}	
	}

}

void CCentroid::Generate_Reconstructor_New()
{
	m_bRecon = false;

		
	unsigned long len=(g_AOSACAParams->NUMACTS);
	unsigned long ht=(g_AOSACAParams->NUMACTS);
	double *temp0;	
	temp0 = new double[len*ht];
	memset(temp0, 0, (len*ht)*sizeof(double));
	
	MD_TmulM( &temp0, &m_dPmat_new, &m_dPmat_new, (m_nTotalCentroids<<1), (g_AOSACAParams->NUMACTS), (g_AOSACAParams->NUMACTS));
	
	//tip/tilt penalization
	double u;
	u=0.01;
	if (m_bPmat_Zernike_ready && m_bPenalizeTipTilt)
	{
		double *P_tiptilt;
		P_tiptilt = new double[len*ht];
		memset(P_tiptilt, 0, (len*ht) * sizeof(double));
		MD_TmulM(&P_tiptilt, &m_dPmat_Zernike, &m_dPmat_Zernike, 2, (g_AOSACAParams->NUMACTS), (g_AOSACAParams->NUMACTS));
		//
		MD_mulC(&P_tiptilt, &P_tiptilt, (g_AOSACAParams->NUMACTS), (g_AOSACAParams->NUMACTS), u);
		MD_addM(&temp0, &temp0, &P_tiptilt, (g_AOSACAParams->NUMACTS), (g_AOSACAParams->NUMACTS));
		delete[] P_tiptilt, P_tiptilt = NULL;

	}

	double *invtemp;	
	invtemp = new double[len*ht];
	memset(invtemp, 0, (len*ht)*sizeof(double));

	Pinv_SVD(invtemp, temp0,  len , ht, m_nModestoZero);  //SVD
	MD_mulMT(&m_dReconM, &invtemp, &m_dPmat_new, len, ht, (m_nTotalCentroids<<1));

	m_bRecon = true;
	delete [] temp0, temp0 = NULL;
	delete [] invtemp, invtemp = NULL;

}

void CCentroid::set_Pmat_Zernike(double *src)
{
	memset(m_dPmat_Zernike, 0, MAX_TERM_NUMBER*(g_AOSACAParams->NUMACTS)*sizeof(double));
	MD_transpose(&m_dPmat_Zernike, &src, MAX_TERM_NUMBER, (g_AOSACAParams->NUMACTS));
	m_bPmat_Zernike_ready = true;
}

void CCentroid::Generate_Reconstructor_Zernike()
{		
	unsigned long len=(g_AOSACAParams->NUMACTS);
	unsigned long ht=(g_AOSACAParams->NUMACTS);
	double *temp0;	
	temp0 = new double[len*ht];
	memset(temp0, 0, (len*ht)*sizeof(double));
	double *invtemp;	
	invtemp = new double[len*ht];
	memset(invtemp, 0, (len*ht)*sizeof(double));
	
	MD_TmulM( &temp0, &m_dPmat_Zernike, &m_dPmat_Zernike, MAX_TERM_NUMBER, (g_AOSACAParams->NUMACTS), (g_AOSACAParams->NUMACTS) );
	
	Pinv_SVD(invtemp, temp0,  len , ht, m_nModestoZero);  //SVD
	MD_mulMT(&m_dReconM_Zer, &invtemp, &m_dPmat_Zernike, len, ht, MAX_TERM_NUMBER);
	m_bReconM_Zer_ready=true;
	delete [] temp0, temp0 = NULL;
	delete [] invtemp, invtemp = NULL;

}

void CCentroid::Pinv_SVD(double *MA_pinv, double *MA, unsigned long len , unsigned long ht, unsigned short CutTermNum )
{

		double *Umat, *WImat, *Vmat;
		Umat = new double[ht*len];
		WImat = new double[len*len];
		Vmat = new double[ len*len];

	double *temp;	
	temp = new double[len*len];
	memset(temp, 0, (len*len)*sizeof(double));

	double *W, *MOne;
	W = new double[len];
	MOne = new double[ len*len]; 
	MD_equ1( &MOne, len);

	MD_SVdecompose( &Umat, &Vmat, W, &MA, ht, len);	
	MD_SVsort(&Umat, &Vmat, W, &Umat, &Vmat, W, ht, len);


	//any singular value less than tolerance are treated as zero
	unsigned int i;
	for (i=0; i<len; i++)
	{
		if (W[i]<0.0000000001)
		{
			W[i]=0;
		}
		else
		{
			W[i]=1/W[i];
		}
	}

	for (i=1; i<CutTermNum; i++)
		W[len-i] = 0;


	MD_mulMdia( &WImat, &MOne, W, len, len);
	MD_mulM(&temp, &Vmat, &WImat, len, len, len);
	MD_mulMT(&MA_pinv, &temp, &Umat, len, len, ht);


	delete [] W, W = NULL;
	delete [] MOne, MOne = NULL;
	delete [] temp, temp = NULL;
	delete [] Umat, Umat=NULL;
	delete [] WImat, WImat=NULL;
	delete [] Vmat, Vmat=NULL;
}


// Number of lenslets inside the control pupil of diameter pupildia [mm] (same test as Update_bUse_centroid)
unsigned short CCentroid::CountInPupil(double pupildia)
{
	unsigned short count = 0;
	if (!IsSearchArrayReady())
		return 0;
	for (int boxindex = 0; boxindex < m_nTotalCentroids; boxindex++)
		if (m_dWFS_Lens_Position_mm[boxindex] <= pupildia / 2. * g_AOSACAParams->MAGNIFICATION)
			count++;
	return count;
}

// Control pupil and min. number of spots, applied now (AO thread not running)
void CCentroid::SetPupil(double pupildia, short minCent)
{
	InterlockedExchange(&m_lPupilPending, 0);	// a pending request from a running loop is outdated
	Update_bUse_centroid(pupildia);
	set_MinCentroids(minCent);
}

// Control pupil and min. number of spots, applied by the AO thread before its next iteration
// (ApplyPendingPupil), so the loop never uses a half updated reconstructor
void CCentroid::RequestPupil(double pupildia, short minCent)
{
	m_dPendingPupil = pupildia;
	m_sPendingMinCent = minCent;
	InterlockedExchange(&m_lPupilPending, 1);
}

void CCentroid::ApplyPendingPupil()
{
	if (InterlockedExchange(&m_lPupilPending, 0))
	{
		Update_bUse_centroid(m_dPendingPupil);
		set_MinCentroids(m_sPendingMinCent);
	}
}

unsigned short  CCentroid::Update_bUse_centroid(double pupildia) // Also updates the used actuators
{
	int boxindex;
	unsigned short use_count = 0;
	double pupilradius = pupildia / 2.;

	for (boxindex=0;boxindex<m_nTotalCentroids;boxindex++)
	{

		if (m_dWFS_Lens_Position_mm	[boxindex]>(pupilradius*g_AOSACAParams->MAGNIFICATION))
		{
			m_centroid_matrix->m_bUse_centroid[boxindex] =0;			
		}	
		else
		{
			m_centroid_matrix->m_bUse_centroid[boxindex] = 1;
			use_count++;
		}
	}

	// added by Francesco 2016
	// same margin as m_dActMaskFull, so the full pupil uses all actuators
	double dmRadius = pupilradius * 1000 * DM_BEAM_DIAMETER_MICRONS / g_AOSACAParams->PUPIL_FIT_SIZE_MICRONS;
	VD_cmp_leC(m_dActMask, m_dAct_Positions_um_squared, g_AOSACAParams->DMGRID*g_AOSACAParams->DMGRID, pow(1.25*dmRadius, 2));

	int countActuator;
	countActuator = 0;
	for (int ii = 0; ii < (g_AOSACAParams->DMGRID*g_AOSACAParams->DMGRID); ii++)
	{
		if (m_dActMaskFull[ii] == 1)
		{
			m_bUse_actuator[countActuator] = (m_dActMask[ii] != 0);
			countActuator++;
		}
	}
	// end

	pupil_usedforcorrection = pupildia;

	if (m_bRenewPmat== false)
		Generate_PTPmat();
	pupil_usedforcorrection=pupilradius*2;
	return use_count;
}

//temporary function for Wolf's WFS camera, must be removed once the camera is updated
CDPoint CCentroid::compute2DPolygonCentroid(unsigned short start_ind_x, unsigned short start_ind_y)
{
    CDPoint centroid;
	CDPoint* indicies;
	indicies = new CDPoint[8];
	centroid.x = 0;
	centroid.y = 0;
    double signedArea = 0.0;
    double x0 = 0.0; // Current vertex X
    double y0 = 0.0; // Current vertex Y
    double x1 = 0.0; // Next vertex X
    double y1 = 0.0; // Next vertex Y
    double a = 0.0;  // Partial signed area

	indicies[0].x = m_centroid_matrix->m_dCentroidV[m_sGrid_array[(start_ind_y-1)*g_AOSACAParams->LENSLETGRID+(start_ind_x-1)]];
	indicies[0].y = m_centroid_matrix->m_dCentroidV[m_sGrid_array[(start_ind_y-1)*g_AOSACAParams->LENSLETGRID+(start_ind_x-1)] + m_nTotalCentroids];
	indicies[1].x = m_centroid_matrix->m_dCentroidV[m_sGrid_array[(start_ind_y-1)*g_AOSACAParams->LENSLETGRID+(start_ind_x)]];
	indicies[1].y = m_centroid_matrix->m_dCentroidV[m_sGrid_array[(start_ind_y-1)*g_AOSACAParams->LENSLETGRID+(start_ind_x)] + m_nTotalCentroids];
	indicies[2].x = m_centroid_matrix->m_dCentroidV[m_sGrid_array[(start_ind_y-1)*g_AOSACAParams->LENSLETGRID+(start_ind_x+1)]];
	indicies[2].y = m_centroid_matrix->m_dCentroidV[m_sGrid_array[(start_ind_y-1)*g_AOSACAParams->LENSLETGRID+(start_ind_x+1)] + m_nTotalCentroids];
	indicies[3].x = m_centroid_matrix->m_dCentroidV[m_sGrid_array[(start_ind_y)*g_AOSACAParams->LENSLETGRID+(start_ind_x+1)]];
	indicies[3].y = m_centroid_matrix->m_dCentroidV[m_sGrid_array[(start_ind_y)*g_AOSACAParams->LENSLETGRID+(start_ind_x+1)] + m_nTotalCentroids];
	indicies[4].x = m_centroid_matrix->m_dCentroidV[m_sGrid_array[(start_ind_y+1)*g_AOSACAParams->LENSLETGRID+(start_ind_x+1)]];
	indicies[4].y = m_centroid_matrix->m_dCentroidV[m_sGrid_array[(start_ind_y+1)*g_AOSACAParams->LENSLETGRID+(start_ind_x+1)] + m_nTotalCentroids];
	indicies[5].x = m_centroid_matrix->m_dCentroidV[m_sGrid_array[(start_ind_y+1)*g_AOSACAParams->LENSLETGRID+(start_ind_x)]];
	indicies[5].y = m_centroid_matrix->m_dCentroidV[m_sGrid_array[(start_ind_y+1)*g_AOSACAParams->LENSLETGRID+(start_ind_x)] + m_nTotalCentroids];
	indicies[6].x = m_centroid_matrix->m_dCentroidV[m_sGrid_array[(start_ind_y+1)*g_AOSACAParams->LENSLETGRID+(start_ind_x-1)]];
	indicies[6].y = m_centroid_matrix->m_dCentroidV[m_sGrid_array[(start_ind_y+1)*g_AOSACAParams->LENSLETGRID+(start_ind_x-1)] + m_nTotalCentroids];
	indicies[7].x = m_centroid_matrix->m_dCentroidV[m_sGrid_array[(start_ind_y)*g_AOSACAParams->LENSLETGRID+(start_ind_x-1)]];
	indicies[7].y = m_centroid_matrix->m_dCentroidV[m_sGrid_array[(start_ind_y)*g_AOSACAParams->LENSLETGRID+(start_ind_x-1)] + m_nTotalCentroids];

    // For all indicies except last
    int i=0;	
    for (i=0; i<7; ++i)
    {
        x0 = indicies[i].x;
        y0 = indicies[i].y;
        x1 = indicies[i+1].x;
        y1 = indicies[i+1].y;
        a = x0*y1 - x1*y0;
        signedArea += a;
        centroid.x += (x0 + x1)*a;
        centroid.y += (y0 + y1)*a;
    }

    // Do last vertex
    x0 = indicies[i].x;
    y0 = indicies[i].y;
    x1 = indicies[0].x;
    y1 = indicies[0].y;

	delete [] indicies;

    a = x0*y1 - x1*y0;
    signedArea += a;
    centroid.x += (x0 + x1)*a;
    centroid.y += (y0 + y1)*a;

    signedArea *= 0.5;
    centroid.x /= (6.0*signedArea);
    centroid.y /= (6.0*signedArea);

    return centroid;
}