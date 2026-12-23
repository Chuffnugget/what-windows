#pragma once

namespace SidebarScript {
// Runs in WebView2's renderer, not Qt's GUI thread. Follow only the two HA
// shell roots; dashboard cards and sensor updates never trigger a DOM scan.
// These selectors and CSS variables belong to HA's frontend, so leave other
// sites and mobile/modal menus alone when that shell is absent.
// Split the injected script into adjacent literals for MSVC's per-literal size limit.
inline constexpr auto source = LR"JS(
(() => {
    if (window !== window.top) return;
    let width = 256;
    let current = null;
    let attachment = 0;
    let dispose = () => {};
    const send = value => window.chrome.webview.postMessage(value);
    function applyWidth(main) {
        if (!main) return;
        const value = width + 'px';
        if (main.style.getPropertyValue('--what-sidebar-width') !== value)
            main.style.setProperty('--what-sidebar-width', value);
    }
    function describe(main, grip) {
        const value = String(main.hasAttribute('expanded') ? width : 56);
        if (grip && grip.getAttribute('aria-valuenow') !== value)
            grip.setAttribute('aria-valuenow', value);
    }
    window.chrome.webview.addEventListener('message', event => {
        const data = event.data;
        if (data?.type !== 'what-sidebar' || !Number.isInteger(data.width)
            || data.width < 180 || data.width > 420) return;
        width = data.width;
        applyWidth(current);
        if (current) describe(current, current.shadowRoot?.getElementById('what-sidebar-grip'));
    });

    async function attach(main) {
        // A router can detach and remount the same element before its
        // updateComplete resolves. Only the newest attachment owns a grip.
        const version = ++attachment;
        dispose();
        dispose = () => {};
        current = main;
        if (!main) return;
        await customElements.whenDefined('home-assistant-main');
        await main.updateComplete;
        if (version !== attachment || current !== main || !main.isConnected || !main.shadowRoot) return;
        const root = main.shadowRoot;
        if (root.querySelector('ha-sidebar')) {
            install(main);
            return;
        }

        // A replacement shell can finish its first update before its drawer
        // is populated. Watch only the shell and drawer until the rail exists.
        const wait = new MutationObserver(() => {
            if (version !== attachment || current !== main || !main.isConnected) return;
            if (!root.querySelector('ha-sidebar')) {
                watchDrawer();
                return;
            }
            wait.disconnect();
            install(main);
        });
        const watchDrawer = () => {
            const drawer = root.querySelector('ha-drawer');
            if (drawer) wait.observe(drawer, {childList: true});
        };
        wait.observe(root, {childList: true});
        watchDrawer();
        dispose = () => {
            wait.disconnect();
            main.style.removeProperty('--what-sidebar-width');
        };
    }

    function install(main) {

        const style = document.createElement('style');
        style.textContent = `
            :host([expanded]:not([modal])) {
                --ha-sidebar-width: calc(var(--what-sidebar-width) + var(--safe-area-inset-left, 0px));
                --ha-sidebar-expanded-width: var(--what-sidebar-width);
                --ha-sidebar-expanded-item-width: calc(var(--what-sidebar-width) - 8px);
            }
            :host([modal]) #what-sidebar-grip { display: none; }
            #what-sidebar-grip {
                position: fixed; top: 0; bottom: 0;
                inset-inline-start: calc(var(--ha-sidebar-width) - 4px);
                width: 8px; z-index: 6; cursor: ew-resize;
                touch-action: none; user-select: none; outline: none;
            }
            #what-sidebar-grip:hover, #what-sidebar-grip:focus-visible,
            #what-sidebar-grip[data-dragging] {
                background: var(--primary-color); opacity: .65;
            }`;
)JS" LR"JS(
        const grip = document.createElement('div');
        grip.id = 'what-sidebar-grip';
        grip.tabIndex = 0;
        grip.setAttribute('role', 'separator');
        grip.setAttribute('aria-orientation', 'vertical');
        grip.setAttribute('aria-label', 'Resize Home Assistant sidebar');
        grip.setAttribute('aria-valuemin', '56');
        grip.setAttribute('aria-valuemax', '420');
        grip.title = 'Drag to resize. Drag left to collapse. Double click or press Enter to toggle.';
        applyWidth(main);
        main.shadowRoot.append(style, grip);

        const expanded = () => main.hasAttribute('expanded');
        const menu = open => {
            if (open !== expanded()) main.dispatchEvent(new CustomEvent('hass-toggle-menu', {
                detail: { open }, bubbles: true, composed: true
            }));
        };
        const aria = () => describe(main, grip);
        const observer = new MutationObserver(aria);
        observer.observe(main, { attributes: true, attributeFilter: ['expanded', 'modal'] });
        aria();
        let dragging = false;
        let frame = 0;
        let pendingX = 0;
        function resizeTo(value) {
            menu(value >= 136);
            if (value >= 136) {
                width = Math.max(180, Math.min(420, Math.round(value)));
                applyWidth(main);
            }
            aria();
        }
        function move() {
            frame = 0;
            const rect = (main.shadowRoot.querySelector('ha-drawer') || main).getBoundingClientRect();
            resizeTo(getComputedStyle(main).direction === 'rtl' ? rect.right - pendingX : pendingX - rect.left);
        }
        grip.addEventListener('pointerdown', event => {
            if (event.button !== 0 || main.hasAttribute('modal')) return;
            dragging = true;
            grip.dataset.dragging = '';
            grip.setPointerCapture(event.pointerId);
            event.preventDefault();
        });
        grip.addEventListener('pointermove', event => {
            if (!dragging) return;
            pendingX = event.clientX;
            if (!frame) frame = requestAnimationFrame(move);
        });
        function finish() {
            if (!dragging) return;
            dragging = false;
            delete grip.dataset.dragging;
            if (frame) { cancelAnimationFrame(frame); move(); }
            send('what:sidebar-width:' + width);
        }
        grip.addEventListener('pointerup', finish);
        grip.addEventListener('lostpointercapture', finish);
        grip.addEventListener('pointercancel', finish);
        grip.addEventListener('dblclick', () => menu(!expanded()));
        grip.addEventListener('keydown', event => {
            const rtl = getComputedStyle(main).direction === 'rtl';
            if (event.key === 'Enter' || event.key === ' ') menu(!expanded());
            else if (event.key === (rtl ? 'ArrowRight' : 'ArrowLeft')) {
                if (expanded()) resizeTo(width <= 180 ? 56 : width - 20);
            } else if (event.key === (rtl ? 'ArrowLeft' : 'ArrowRight')) resizeTo(expanded() ? width + 20 : width);
            else return;
            event.preventDefault();
            send('what:sidebar-width:' + width);
        });
        dispose = () => {
            observer.disconnect();
            cancelAnimationFrame(frame);
            grip.remove();
            style.remove();
            main.style.removeProperty('--what-sidebar-width');
        };
        send('what:sidebar-ready');
    }

    async function start() {
        await customElements.whenDefined('home-assistant');
        const shell = document.querySelector('home-assistant');
        if (!shell) return;
        await shell.updateComplete;
        if (!shell.shadowRoot) return;
        const check = () => {
            const main = shell.shadowRoot.querySelector('home-assistant-main');
            if (main !== current) attach(main);
        };
        const observer = new MutationObserver(check);
        observer.observe(shell.shadowRoot, { childList: true });
        check();
        // A page held in the back/forward cache resumes with its DOM and
        // listeners intact. Leave the grip and width in place while frozen.
        window.addEventListener('pagehide', event => {
            if (event.persisted) return;
            observer.disconnect();
            dispose();
            current = null;
        });
        window.addEventListener('pageshow', event => {
            if (event.persisted && current) send('what:sidebar-ready');
        });
    }
    if (document.readyState === 'loading') document.addEventListener('DOMContentLoaded', start, { once: true });
    else start();
})();
)JS";
} // namespace SidebarScript
