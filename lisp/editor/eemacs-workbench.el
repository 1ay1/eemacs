;;; eemacs-workbench.el --- what the rest of the window shares: panels, this program  -*- lexical-binding: t -*-

;; What a newcomer sees around the text in Zed, for Beginner mode:
;;
;;   the left dock's Git and Outline panels (`eemacs--panel-state')
;;   fold arrows beside the line numbers (`eemacs--fold-marks')
;;   Go Back / Go Forward, through the places visited
;;   preview tabs: a file only looked at gives its tab to the next one
;;   the find bar's Match Case / Whole Word / Regex / Select All
;;   Zed's keys for all of it, Ctrl+K's among them
;;
;; The frontends draw; everything here is ordinary commands and state.

(require 'cl-lib)
(require 'seq)
(defvar isearch-mode-map) (defvar isearch-regexp) (defvar isearch-regexp-function)
(defvar isearch-opoint) (defvar isearch-success) (defvar isearch-error) (defvar isearch-other-end)
(defvar isearch-case-fold-search) (defvar isearch-string)
(defvar treesit-primary-parser)

(defvar eemacs-has-panels nil "The frontend draws side panels (the window does, a terminal doesn't).")
(defvar eemacs-program nil "This program's file, when it really runs in a window: it may open more.")

(provide 'eemacs-workbench)
;;; eemacs-workbench.el ends here
