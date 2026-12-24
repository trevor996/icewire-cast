package com.obsproject.studio;

import android.app.Activity;
import android.app.AlertDialog;
import android.net.Uri;
import android.view.ViewGroup;
import android.view.WindowManager;
import android.webkit.CookieManager;
import android.webkit.WebChromeClient;
import android.webkit.WebResourceError;
import android.webkit.WebResourceRequest;
import android.webkit.WebSettings;
import android.webkit.WebView;
import android.webkit.WebViewClient;

import java.util.concurrent.atomic.AtomicBoolean;
import java.util.concurrent.atomic.AtomicReference;

/** Runs the existing ICEWIRE security challenge inside a native Android dialog. */
public final class IwcSecurityCheck {
    private static final String CHECK_URL = "https://icewirelive.com/iwc/captcha";
    private static final String CHECK_COMPLETE = "IWC_CAPTCHA_COMPLETE:";
    private final Activity activity;
    private final AtomicBoolean finished = new AtomicBoolean();
    private final AtomicReference<String> token = new AtomicReference<>();
    private AlertDialog dialog;

    private IwcSecurityCheck(Activity activity) {
        this.activity = activity;
    }

    public static IwcSecurityCheck start(Activity activity) {
        if (activity == null || activity.isFinishing() || activity.isDestroyed()) {
            return null;
        }
        IwcSecurityCheck check = new IwcSecurityCheck(activity);
        activity.runOnUiThread(check::show);
        return check;
    }

    public boolean isFinished() {
        return finished.get();
    }

    public String takeToken() {
        return token.getAndSet(null);
    }

    public void cancel() {
        finished.set(true);
        activity.runOnUiThread(() -> {
            if (dialog != null) {
                dialog.dismiss();
            }
        });
    }

    private void show() {
        if (finished.get() || activity.isFinishing() || activity.isDestroyed()) {
            finished.set(true);
            return;
        }
        final WebView browser;
        try {
            browser = new WebView(activity);
        } catch (RuntimeException unavailable) {
            finished.set(true);
            return;
        }
        WebSettings settings = browser.getSettings();
        settings.setJavaScriptEnabled(true);
        settings.setDomStorageEnabled(true);
        settings.setLoadWithOverviewMode(true);
        settings.setUseWideViewPort(true);
        settings.setAllowFileAccess(false);
        settings.setAllowContentAccess(false);
        settings.setMixedContentMode(WebSettings.MIXED_CONTENT_NEVER_ALLOW);
        CookieManager.getInstance().setAcceptThirdPartyCookies(browser, true);
        browser.setWebViewClient(new WebViewClient() {
            @Override
            public boolean shouldOverrideUrlLoading(WebView view, WebResourceRequest request) {
                Uri destination = request.getUrl();
                if (request.isForMainFrame()) {
                    return !CHECK_URL.equals(destination.toString());
                }
                return !("https".equals(destination.getScheme())
                        && "challenges.cloudflare.com".equals(destination.getHost()))
                        && !"about:blank".equals(destination.toString())
                        && !"about:srcdoc".equals(destination.toString());
            }

            @Override
            public void onReceivedError(WebView view, WebResourceRequest request, WebResourceError error) {
                if (request.isForMainFrame() && dialog != null) {
                    dialog.setTitle("Security check could not load");
                }
            }
        });
        browser.setWebChromeClient(new WebChromeClient() {
            @Override
            public void onReceivedTitle(WebView view, String title) {
                if (finished.get() || !CHECK_URL.equals(view.getUrl()) || title == null) {
                    return;
                }
                if (title.startsWith(CHECK_COMPLETE)) {
                    String response = title.substring(CHECK_COMPLETE.length()).trim();
                    if (!response.isEmpty() && response.length() <= 2048) {
                        token.set(response);
                        finished.set(true);
                        dialog.dismiss();
                    }
                } else if ("IWC_CAPTCHA_ERROR".equals(title)) {
                    dialog.setTitle("Security check failed. Try signing in again.");
                } else if ("IWC_CAPTCHA_EXPIRED".equals(title)) {
                    dialog.setTitle("Security check expired. Try signing in again.");
                }
            }
        });
        dialog = new AlertDialog.Builder(activity)
                .setTitle("ICEWIRE Cast security check")
                .setView(browser)
                .setNegativeButton("Cancel", (ignored, button) -> {})
                .create();
        dialog.setOnDismissListener(ignored -> {
            finished.set(true);
            browser.stopLoading();
            if (browser.getParent() instanceof ViewGroup) {
                ((ViewGroup) browser.getParent()).removeView(browser);
            }
            browser.destroy();
            dialog = null;
        });
        dialog.show();
        if (dialog.getWindow() != null) {
            dialog.getWindow().setFlags(WindowManager.LayoutParams.FLAG_SECURE,
                    WindowManager.LayoutParams.FLAG_SECURE);
            int availableHeight = activity.getResources().getDisplayMetrics().heightPixels;
            dialog.getWindow().setLayout(ViewGroup.LayoutParams.WRAP_CONTENT, availableHeight * 4 / 5);
        }
        browser.loadUrl(CHECK_URL);
    }
}
