// Entry point of the settings page (settings.html, served as vietbrowser://settings/).
import { startPage } from '../start';
import { SettingsModel } from './model.svelte';
import SettingsPage from './SettingsPage.svelte';

void startPage('settings', (client) => new SettingsModel(client), SettingsPage);
