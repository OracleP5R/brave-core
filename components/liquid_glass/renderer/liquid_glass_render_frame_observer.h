// Copyright (c) 2026 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#ifndef BRAVE_COMPONENTS_LIQUID_GLASS_RENDERER_LIQUID_GLASS_RENDER_FRAME_OBSERVER_H_
#define BRAVE_COMPONENTS_LIQUID_GLASS_RENDERER_LIQUID_GLASS_RENDER_FRAME_OBSERVER_H_

#include "base/callback_list.h"
#include "content/public/renderer/render_frame_observer.h"
#include "third_party/blink/public/web/web_document.h"
#include "url/gurl.h"

namespace liquid_glass {

// Injects a browser-controlled user-origin stylesheet into the main document
// before its first paint. Uses a fixed key so live preference updates replace
// the previous sheet instead of accumulating duplicate rules. No page script,
// isolated world, DOM scan or MutationObserver is involved.
class LiquidGlassRenderFrameObserver : public content::RenderFrameObserver {
 public:
  explicit LiquidGlassRenderFrameObserver(content::RenderFrame* render_frame);
  ~LiquidGlassRenderFrameObserver() override;

  LiquidGlassRenderFrameObserver(const LiquidGlassRenderFrameObserver&) =
      delete;
  LiquidGlassRenderFrameObserver& operator=(
      const LiquidGlassRenderFrameObserver&) = delete;

  // content::RenderFrameObserver:
  void ReadyToCommitNavigation(
      blink::WebDocumentLoader* document_loader) override;
  void DidCreateNewDocument() override;
  void DidCreateDocumentElement() override;
  void DidCommitProvisionalLoad(ui::PageTransition transition) override;
  void DidFinishSameDocumentNavigation() override;
  void OnDestruct() override;

 private:
  void UpdateStyleSheet();

  GURL pending_url_;
  blink::WebStyleSheetKey style_sheet_key_;
  bool has_injected_sheet_ = false;
  base::CallbackListSubscription config_subscription_;
};

}  // namespace liquid_glass

#endif  // BRAVE_COMPONENTS_LIQUID_GLASS_RENDERER_LIQUID_GLASS_RENDER_FRAME_OBSERVER_H_
