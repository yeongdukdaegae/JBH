/* d09_find.c — 찾기 · 바꾸기
 * jbdev.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ================= 찾기 · 바꾸기 (Ctrl+F · Ctrl+H) ================= */
static FINDREPLACEW FR;
static wchar_t frWhat[256], frWith[256];

static void cmdFind(int replace) {
    if (CURD < 0) return;
    if (hFind) {
        SetFocus(hFind);
        return;
    }
    ZeroMemory(&FR, sizeof FR);
    FR.lStructSize = sizeof FR;
    FR.hwndOwner = hMain;
    FR.lpstrFindWhat = frWhat;
    FR.wFindWhatLen = 256;
    FR.lpstrReplaceWith = frWith;
    FR.wReplaceWithLen = 256;
    FR.Flags = FR_DOWN;
    {
        CHARRANGE cr;
        SendMessageW(hEdit, EM_EXGETSEL, 0, (LPARAM)&cr);
        if (cr.cpMax > cr.cpMin && cr.cpMax - cr.cpMin < 255) {
            TEXTRANGEW tr = {cr, frWhat};
            SendMessageW(hEdit, EM_GETTEXTRANGE, 0, (LPARAM)&tr);
        }
    }
    hFind = replace && !DOCS[CURD].ro ? ReplaceTextW(&FR) : FindTextW(&FR);
}

static int findNext(DWORD flags) {
    CHARRANGE cr;
    SendMessageW(hEdit, EM_EXGETSEL, 0, (LPARAM)&cr);
    FINDTEXTEXW ft;
    ft.lpstrText = frWhat;
    if (flags & FR_DOWN) {
        ft.chrg.cpMin = cr.cpMax;
        ft.chrg.cpMax = -1;
    } else {
        ft.chrg.cpMin = cr.cpMin;
        ft.chrg.cpMax = 0;
    }
    DWORD f = (flags & (FR_DOWN | FR_MATCHCASE | FR_WHOLEWORD));
    LRESULT r = SendMessageW(hEdit, EM_FINDTEXTEXW, f, (LPARAM)&ft);
    /* 처음부터 다시 */
    if (r < 0 && (flags & FR_DOWN)) {
        ft.chrg.cpMin = 0;
        ft.chrg.cpMax = -1;
        r = SendMessageW(hEdit, EM_FINDTEXTEXW, f, (LPARAM)&ft);
    }
    if (r < 0) {
        status(T(S_NOTFOUND), frWhat);
        return 0;
    }
    SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&ft.chrgText);
    SendMessageW(hEdit, EM_SCROLLCARET, 0, 0);
    return 1;
}

static void onFindMsg(FINDREPLACEW *fr) {
    if (fr->Flags & FR_DIALOGTERM) {
        hFind = NULL;
        return;
    }
    if (CURD < 0) return;
    if (fr->Flags & FR_FINDNEXT) findNext(fr->Flags);
    else if ((fr->Flags & FR_REPLACE) && !DOCS[CURD].ro) {
        CHARRANGE cr;
        SendMessageW(hEdit, EM_EXGETSEL, 0, (LPARAM)&cr);
        wchar_t cur[256] = L"";
        if (cr.cpMax > cr.cpMin && cr.cpMax - cr.cpMin < 255) {
            TEXTRANGEW tr = {cr, cur};
            SendMessageW(hEdit, EM_GETTEXTRANGE, 0, (LPARAM)&tr);
        }
        if ((fr->Flags & FR_MATCHCASE) ? !wcscmp(cur, frWhat) : !_wcsicmp(cur, frWhat))
            SendMessageW(hEdit, EM_REPLACESEL, TRUE, (LPARAM)frWith);
        findNext(fr->Flags | FR_DOWN);
    } else if ((fr->Flags & FR_REPLACEALL) && !DOCS[CURD].ro && frWhat[0]) {
        int n = 0;
        CHARRANGE z = {0, 0};
        SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&z);
        for (;;) {
            FINDTEXTEXW ft;
            ft.lpstrText = frWhat;
            CHARRANGE cr;
            SendMessageW(hEdit, EM_EXGETSEL, 0, (LPARAM)&cr);
            ft.chrg.cpMin = cr.cpMax;
            ft.chrg.cpMax = -1;
            if (SendMessageW(hEdit, EM_FINDTEXTEXW, (fr->Flags & (FR_MATCHCASE | FR_WHOLEWORD)) | FR_DOWN,
                             (LPARAM)&ft) < 0)
                break;
            SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&ft.chrgText);
            SendMessageW(hEdit, EM_REPLACESEL, TRUE, (LPARAM)frWith);
            if (++n > 100000) break;
        }
        status(T(S_REPLACED), n);
    }
}
