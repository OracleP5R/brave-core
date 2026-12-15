// Copyright (c) 2026 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

import 'chrome://resources/cr_elements/cr_button/cr_button.js'
import 'chrome://resources/cr_elements/cr_input/cr_input.js'
import 'chrome://resources/cr_elements/cr_slider/cr_slider.js'

import '../controls/settings_dropdown_menu.js'
import '../controls/settings_toggle_button.js'
import '../settings_page/settings_section.js'
import '../settings_shared.css.js'
import '../settings_vars.css.js'

import {PrefServiceObserverMixin, PrefServiceObserverMixinInterface} from '../pref_service_observer_mixin.js'
import {I18nMixin, I18nMixinInterface} from 'chrome://resources/cr_elements/i18n_mixin.js'
import {PolymerElement} from 'chrome://resources/polymer/v3_0/polymer/polymer_bundled.min.js'
import {loadTimeData} from '../i18n_setup.js'

import {getTemplate} from './liquid_glass.html.js'

const kEnabledPref = 'brave.liquid_glass.enabled'
const kOpacityPref = 'brave.liquid_glass.opacity'
const kBlurPref = 'brave.liquid_glass.blur'
const kExcludedSitesPref = 'brave.liquid_glass.excluded_sites'

type PrefObject<T> = chrome.settingsPrivate.PrefObject<T>
type PrefsChangedListener = (prefs: chrome.settingsPrivate.PrefObject[]) => void

const SettingsBraveAppearanceLiquidGlassElementBase =
    PrefServiceObserverMixin(I18nMixin(PolymerElement)) as {
  new (): PolymerElement & I18nMixinInterface & PrefServiceObserverMixinInterface
}

export class SettingsBraveAppearanceLiquidGlassElement extends
    SettingsBraveAppearanceLiquidGlassElementBase {
  static get is() {
    return 'settings-brave-appearance-liquid-glass'
  }

  static get template() {
    return getTemplate()
  }

  static get properties() {
    return {
      enabledPref_: Object,
      opacityValue_: {
        type: Number,
        value: 60,
      },
      blurValue_: {
        type: Number,
        value: 50,
      },
      excludedSites_: {
        type: Array,
        value: () => [],
      },
      isLiquidGlassNativeSupported_: {
        type: Boolean,
        value: () => loadTimeData.getBoolean('isLiquidGlassNativeSupported'),
      },
      materialOptions_: {
        type: Array,
        value: () => [
          {
            value: 0,
            name: loadTimeData.getString(
                'appearanceSettingsLiquidGlassMaterialSystem'),
          },
          {
            value: 1,
            name: loadTimeData.getString(
                'appearanceSettingsLiquidGlassMaterialMica'),
          },
          {
            value: 2,
            name: loadTimeData.getString(
                'appearanceSettingsLiquidGlassMaterialAcrylic'),
          },
          {
            value: 3,
            name: loadTimeData.getString(
                'appearanceSettingsLiquidGlassMaterialTinted'),
          },
        ],
      },
      newSite_: {
        type: String,
        value: '',
      },
    }
  }

  declare private enabledPref_: PrefObject<boolean>|undefined
  declare private opacityValue_: number
  declare private blurValue_: number
  declare private excludedSites_: string[]
  declare private isLiquidGlassNativeSupported_: boolean
  declare private materialOptions_: Array<{value: number, name: string}>
  declare private newSite_: string
  private prefsChangedListener_: PrefsChangedListener|null = null

  override connectedCallback() {
    super.connectedCallback()
    this.mirrorPref(kEnabledPref, 'enabledPref_')

    for (const key of [
      kOpacityPref, kBlurPref, kExcludedSitesPref]) {
      chrome.settingsPrivate.getPref(key).then(
          (pref: PrefObject<unknown>) => this.onPrefChanged_(pref))
    }

    this.prefsChangedListener_ = (prefs) => {
      for (const pref of prefs) {
        this.onPrefChanged_(pref)
      }
    }
    chrome.settingsPrivate.onPrefsChanged.addListener(
        this.prefsChangedListener_)
  }

  override disconnectedCallback() {
    super.disconnectedCallback()
    if (this.prefsChangedListener_) {
      chrome.settingsPrivate.onPrefsChanged.removeListener(
          this.prefsChangedListener_)
      this.prefsChangedListener_ = null
    }
  }

  private shouldShowControls_(
      enabled: boolean|undefined, supported: boolean): boolean {
    return !!enabled && supported
  }

  private onPrefChanged_(pref: PrefObject<unknown>) {
    switch (pref.key) {
      case kOpacityPref:
        this.opacityValue_ = Number(pref.value)
        break
      case kBlurPref:
        this.blurValue_ = Number(pref.value)
        break
      case kExcludedSitesPref:
        this.excludedSites_ =
          Array.isArray(pref.value) ? (pref.value as string[]).slice() : []
        break
    }
  }

  private onOpacityChanged_(event: CustomEvent<{value: number}>) {
    chrome.settingsPrivate.setPref(kOpacityPref, Math.round(event.detail.value))
  }

  private onBlurChanged_(event: CustomEvent<{value: number}>) {
    chrome.settingsPrivate.setPref(kBlurPref, Math.round(event.detail.value))
  }

  private normalizeSite_(input: string): string {
    let value = input.trim().toLowerCase()
    if (!value) {
      return ''
    }
    if (value.includes('://')) {
      try {
        return new URL(value).hostname
      } catch {
        return ''
      }
    }
    value = value.split(/[/?#]/)[0]
    if (value.startsWith('[*.]')) {
      value = value.slice(4)
    } else if (value.startsWith('*.')) {
      value = value.slice(2)
    }
    return value.split(':')[0]
  }

  private onAddSiteClick_() {
    const site = this.normalizeSite_(this.newSite_)
    if (!site || this.excludedSites_.includes(site)) {
      return
    }
    const sites = [...this.excludedSites_, site]
    chrome.settingsPrivate.setPref(kExcludedSitesPref, sites).then(() => {
      this.excludedSites_ = sites
      this.newSite_ = ''
    })
  }

  private onRemoveSiteClick_(event: {model: {index: number}}) {
    const sites = this.excludedSites_.filter(
        (_, index) => index !== event.model.index)
    chrome.settingsPrivate.setPref(kExcludedSitesPref, sites).then(() => {
      this.excludedSites_ = sites
    })
  }
}

customElements.define(
    SettingsBraveAppearanceLiquidGlassElement.is,
    SettingsBraveAppearanceLiquidGlassElement)
