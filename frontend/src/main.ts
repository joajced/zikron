// Older iOS WebKit throws on :popover-open, even when just closing an idle menu.
import '@oddbird/popover-polyfill';
import { mount } from 'svelte';
import App from './App.svelte';
import './app.css';
import './browse.css';

mount(App, {
  target: document.getElementById('app')!
});
