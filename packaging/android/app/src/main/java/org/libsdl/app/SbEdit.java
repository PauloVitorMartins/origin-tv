package org.libsdl.app;

import android.content.Context;
import android.text.Editable;
import android.text.InputType;
import android.view.KeyEvent;
import android.view.View;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputConnection;
import android.view.inputmethod.InputMethodManager;
import android.widget.RelativeLayout;

/* SDL's hidden field, told what kind of field it types for (plat.h KB_*: text, search, e-mail, name, secret) AND seeded
   with the field's existing text so Android 11+ / Fire OS 8 IMEs never lose Backspace or hide what was already typed.
   In SDL's package: DummyEdit and SDLInputConnection are package-private. */
public class SbEdit extends DummyEdit {
    static volatile int kind;            // the field now (KB_*)
    static volatile String seed = "";    // the field's current text (empty for passwords)
    int given = -1;                      // the kind the input method was last told

    SbEdit(Context c) { super(c); }

    /* CUSTOM_FORK: fix SDLInputConnection on Android 11+ (API 30+) & Fire OS 8 where deleteSurroundingText() silently
       swallowed Backspace once the internal EditText was empty or out of sync with C's text buffer. */
    static class SbInputConnection extends SDLInputConnection {
        SbInputConnection(View targetView, boolean fullEditor, String initial) {
            super(targetView, fullEditor);
            if (initial != null && !initial.isEmpty()) {
                mEditText.setText(initial);
                mEditText.setSelection(initial.length());
                mCommittedText = initial;
            }
        }

        @Override public boolean deleteSurroundingText(int beforeLength, int afterLength) {
            if (beforeLength > 0 && afterLength == 0) {
                Editable ed = getEditable();
                int avail = ed != null ? Math.max(0, mEditText.getSelectionStart()) : 0;
                if (avail <= 0) {
                    for (int i = 0; i < beforeLength; i++)
                        nativeGenerateScancodeForUnichar('\b');
                    return true;
                }
                int extra = beforeLength - avail;
                boolean ok = super.deleteSurroundingText(Math.min(beforeLength, avail), 0);
                for (int i = 0; i < extra; i++)
                    nativeGenerateScancodeForUnichar('\b');
                return ok || extra > 0;
            }
            return super.deleteSurroundingText(beforeLength, afterLength);
        }

        @Override public boolean sendKeyEvent(KeyEvent event) {
            if (event != null && event.getKeyCode() == KeyEvent.KEYCODE_DEL
                    && event.getAction() == KeyEvent.ACTION_DOWN) {
                Editable ed = getEditable();
                if (ed == null || ed.length() == 0) {
                    nativeGenerateScancodeForUnichar('\b');
                    return true;
                }
            }
            return super.sendKeyEvent(event);
        }
    }

    @Override public InputConnection onCreateInputConnection(EditorInfo a) {
        int k = kind; given = k;
        String initial = (k == 4 || seed == null) ? "" : seed;
        ic = new SbInputConnection(this, true, initial);
        a.inputType = InputType.TYPE_CLASS_TEXT;
        a.imeOptions = EditorInfo.IME_FLAG_NO_EXTRACT_UI | EditorInfo.IME_FLAG_NO_FULLSCREEN;
        switch (k) {   // one line, so the action key is shown instead of a new line (it still comes to SDL as Enter)
            case 1: a.inputType = InputType.TYPE_CLASS_TEXT; a.imeOptions |= EditorInfo.IME_ACTION_SEARCH; break;
            case 2: a.inputType = InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_EMAIL_ADDRESS; a.imeOptions |= EditorInfo.IME_ACTION_NEXT; break;
            case 3: a.inputType = InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_CAP_WORDS; a.imeOptions |= EditorInfo.IME_ACTION_DONE; break;
            case 4: a.inputType = InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_PASSWORD;
                    a.imeOptions |= EditorInfo.IME_ACTION_DONE | EditorInfo.IME_FLAG_NO_PERSONALIZED_LEARNING; break;
            default: a.imeOptions |= EditorInfo.IME_ACTION_DONE; break;
        }
        return ic;
    }

    /* (the UI thread, after SDL's onCreate) SDL's field is this one: made before SDL's first keyboard would make its own,
       left out of the layout's way until then */
    public static void install(Context c) {
        if (SDLActivity.mTextEdit != null || SDLActivity.mLayout == null) return;
        SbEdit e = new SbEdit(c);
        e.setVisibility(View.GONE);
        SDLActivity.mLayout.addView(e, new RelativeLayout.LayoutParams(0, 0));
        SDLActivity.mTextEdit = e;
    }

    /* (the UI thread) the next field's text + kind; restarts an already-attached IME so it reflects the new buffer */
    public static void setField(Context c, String text, int k) {
        kind = k;
        seed = (text != null && k != 4) ? text : "";
        DummyEdit d = SDLActivity.mTextEdit;
        if (!(d instanceof SbEdit)) return;
        InputMethodManager imm = (InputMethodManager) c.getSystemService(Context.INPUT_METHOD_SERVICE);
        if (imm != null && (((SbEdit) d).given >= 0)) imm.restartInput(d);
    }

    public static void setKind(Context c, int k) {
        setField(c, "", k);
    }
}
