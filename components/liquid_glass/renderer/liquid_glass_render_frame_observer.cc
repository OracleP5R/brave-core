// Copyright (c) 2026 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#include "brave/components/liquid_glass/renderer/liquid_glass_render_frame_observer.h"

#include <utility>

#include "base/functional/bind.h"
#include "brave/components/liquid_glass/common/liquid_glass_settings.h"
#include "brave/components/liquid_glass/renderer/liquid_glass_renderer_config.h"
#include "content/public/renderer/render_frame.h"
#include "third_party/blink/public/platform/web_string.h"
#include "third_party/blink/public/platform/web_url.h"
#include "third_party/blink/public/web/web_css_origin.h"
#include "third_party/blink/public/web/web_document_loader.h"
#include "third_party/blink/public/web/web_local_frame.h"
#include "ui/base/page_transition_types.h"

namespace liquid_glass {
namespace {

constexpr char kStyleSheetKey[] = "brave-liquid-glass";

}  // namespace

LiquidGlassRenderFrameObserver::LiquidGlassRenderFrameObserver(
    content::RenderFrame* render_frame)
    : content::RenderFrameObserver(render_frame),
      style_sheet_key_(blink::WebString::FromUtf8(kStyleSheetKey)) {
  config_subscription_ = LiquidGlassRendererConfig::Get().Subscribe(
      base::BindRepeating(&LiquidGlassRenderFrameObserver::UpdateStyleSheet,
                          base::Unretained(this)));
}

LiquidGlassRenderFrameObserver::~LiquidGlassRenderFrameObserver() = default;

void LiquidGlassRenderFrameObserver::ReadyToCommitNavigation(
    blink::WebDocumentLoader* document_loader) {
  if (document_loader) {
    pending_url_ = static_cast<GURL>(document_loader->GetUrl());
  }
  UpdateStyleSheet();
}

void LiquidGlassRenderFrameObserver::DidCreateNewDocument() {
  UpdateStyleSheet();
}

void LiquidGlassRenderFrameObserver::DidCreateDocumentElement() {
  // Earliest reliable point before the first paint of a new document.
  UpdateStyleSheet();
}

void LiquidGlassRenderFrameObserver::DidCommitProvisionalLoad(
    ui::PageTransition transition) {
  UpdateStyleSheet();
}

void LiquidGlassRenderFrameObserver::DidFinishSameDocumentNavigation() {
  UpdateStyleSheet();
}

void LiquidGlassRenderFrameObserver::OnDestruct() {
  delete this;
}

void LiquidGlassRenderFrameObserver::UpdateStyleSheet() {
  if (!render_frame() || !render_frame()->IsMainFrame()) {
    return;
  }
  blink::WebLocalFrame* web_frame = render_frame()->GetWebFrame();
  if (!web_frame) {
    return;
  }
  blink::WebDocument document = web_frame->GetDocument();
  if (document.IsNull() || !document.IsActive()) {
    return;
  }

  GURL url = static_cast<GURL>(document.Url());
  if (!url.is_valid() || url.is_empty()) {
    url = pending_url_;
  }

  const LiquidGlassRendererConfig& config = LiquidGlassRendererConfig::Get();
  const bool apply =
      config.enabled() && !config.style_sheet().empty() &&
      !IsExcluded(url, config.excluded_sites());

  if (has_injected_sheet_) {
    document.RemoveInsertedStyleSheet(style_sheet_key_,
                                      blink::WebCssOrigin::kUser);
    has_injected_sheet_ = false;
  }
  if (!apply) {
    return;
  }

  document.InsertStyleSheet(
      blink::WebString::FromUtf8(config.style_sheet()), &style_sheet_key_,
      blink::WebCssOrigin::kUser, blink::BackForwardCacheAware::kAllow);
  has_injected_sheet_ = true;
}

}  // namespace liquid_glass
