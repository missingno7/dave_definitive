'use strict';
module.exports = function(emit) {
    // All dynamic data remains in the game's own HUD objects.
    emit('backgrounds/panel',48,48,`<defs><linearGradient id="glass" x2=".32" y2="1">
        <stop stop-color="#05142c" stop-opacity=".99"/><stop offset=".5" stop-color="#102744" stop-opacity=".96"/>
        <stop offset="1" stop-color="#06102a" stop-opacity=".98"/></linearGradient></defs>
        <rect width="48" height="48" fill="url(#glass)"/>`);
    const corners=[0,1].map(side=>`<g transform="${side?'translate(320 0) scale(-1 1)':''}">
        <path d="M0 199H142L146 196H155M4 197H34L38 195H71" fill="none" stroke="#30455b" stroke-width=".5"/>
        <path d="M0 168H51L43 171H14L0 180Z" fill="#28405a" opacity=".4"/>
        <path d="M0 169H48L43 170H14L0 177Z" fill="#74929c" opacity=".45"/>
        <path d="M0 175L10 170H0ZM0 200L13 200L0 192Z" fill="#deb06b" opacity=".68"/>
        <path d="M0 1H70L75 0H0Z" fill="#457493"/>
        <path d="M0 0H4L0 4Z" fill="#ffdc8d"/>
        </g>`).join('');
    emit('backgrounds/trim',320,200,`<defs>
        <linearGradient id="top" x2="0" y2="1"><stop stop-color="#1b2e47"/><stop offset="1" stop-color="#070e1f"/></linearGradient>
        <linearGradient id="bottom" x2="0" y2="1"><stop stop-color="#071121"/><stop offset=".35" stop-color="#122038"/><stop offset="1" stop-color="#070e1e"/></linearGradient>
        <linearGradient id="shade" x2="0" y2="1"><stop stop-color="#05081d" stop-opacity=".56"/><stop offset="1" stop-color="#04051d" stop-opacity="0"/></linearGradient>
        </defs><rect width="320" height="16" fill="url(#top)"/>
        <rect y="166" width="320" height="34" fill="url(#bottom)"/>
        <rect y="16" width="320" height="18" fill="url(#shade)"/>
        ${corners}
        <path d="M156 196L160 194L164 196L160 198Z" fill="#d2a35f"/>
        <path d="M157 196L160 195L163 196L160 197Z" fill="#fff1ba"/>`);
};
