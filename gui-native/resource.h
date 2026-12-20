/* resource.h - resource and control identifiers of the native GUI. */

#ifndef STSPEECH_GUI_RESOURCE_H
#define STSPEECH_GUI_RESOURCE_H

/* Resources */
#define IDD_MAIN 101
#define IDR_MENU 102
#define IDR_ACCEL 103

/* Controls, in tab order.  tools/test_gui_native.py knows these numbers. */
#define IDC_TEXT_LABEL 1000
#define IDC_TEXT 1001
#define IDC_PHONEME_INPUT 1002
#define IDC_NUMBERS 1003
#define IDC_RATE 1010
#define IDC_RATE_SPIN 1011
#define IDC_PITCH 1012
#define IDC_PITCH_SPIN 1013
#define IDC_INFLECTION 1014
#define IDC_INFLECTION_SPIN 1015
#define IDC_VOLUME 1016
#define IDC_VOLUME_SPIN 1017
#define IDC_PHONEMES 1030
#define IDC_STATUS 1031

/* Commands: a button and a menu item that do the same thing share one. */
#define ID_SPEAK 2000
#define ID_STOP 2001
#define ID_CONVERT 2002
#define ID_SAVE 2003
#define ID_DEFAULTS 2004
#define ID_ABOUT 2005
#define ID_EXIT 2006
#define ID_SELECT_ALL 2007

#ifndef IDC_STATIC
#define IDC_STATIC (-1)
#endif

#endif /* STSPEECH_GUI_RESOURCE_H */
