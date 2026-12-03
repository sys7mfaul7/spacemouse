;;; SPDX-License-Identifier: MIT
;;; Guix packages for spacenavd and spnavcfg.
;;;
;;; libspnav itself is already in official Guix (gnu packages engineering).
;;; spacenavd and spnavcfg are not, so they are packaged here.
;;;
;;; Use with:  guix build -L /path/to/this-repo/guix spacenavd
;;; The companion udev rule, uinput module and Shepherd service snippets
;;; live in ../system-snippets.scm and are documented in docs/install-guix.md.
;;;
;;; spacenavd and spnavcfg themselves are upstream GPL-3.0-or-later;
;;; this file is packaging only and does not vendor their sources.

(define-module (spacemouse packages)
  #:use-module (guix packages)
  #:use-module (gnu packages)
  #:use-module (guix gexp)
  #:use-module (guix download)
  #:use-module (guix utils)
  #:use-module ((guix licenses) #:prefix license:))

(define-public spacenavd
  (package
    (name "spacenavd")
    (version "1.4")
    (source (origin
              (method url-fetch)
              (uri (string-append
                    "https://github.com/FreeSpacenav/spacenavd/releases/download/v"
                    version "/spacenavd-" version ".tar.gz"))
              (sha256
               (base32
                "1q231hxlmz9cjx3fxcn1fjdbdahnscqq4413l5psxh10cphwfmyy"))))
    (build-system (@ (guix build-system gnu) gnu-build-system))
    (arguments
     (list
      #:tests? #f                      ; no test suite
      #:make-flags #~(list (string-append "CC=" #$(cc-for-target)))
      #:phases
      #~(modify-phases %standard-phases
          ;; Hand-written configure defaults to CC=cc, which gnu-build-system
          ;; does not provide (only gcc).  Its first action compiles a tiny
          ;; test program and aborts with "failed to compile test program"
          ;; if that fails.  Unknown flags are ignored, so the failure is
          ;; the missing cc, not --enable-fast-install / --build.
          (replace 'configure
            (lambda* (#:key outputs #:allow-other-keys)
              (setenv "CC" #$(cc-for-target))
              (invoke "./configure"
                      (string-append "--prefix=" (assoc-ref outputs "out"))
                      "--cfgdir=/etc"
                      ;; Wayland: do not call XOpenDisplay.
                      ;; init_x11() runs AFTER the AF_UNIX socket is bound; a blocking
                      ;; XOpenDisplay leaves the socket listening so clients connect, but
                      ;; the daemon never enters its select/accept loop, so it sends nothing.
                      ;; Suspected cause of a silent socket on a Wayland compositor;
                      ;; confirm after installing this build.
                      "--disable-x11")))
          (add-after 'install 'install-spnavrc
            (lambda _
              (let ((share (string-append #$output "/share/spacenavd")))
                (mkdir-p share)
                (copy-file #$(local-file "spnavrc")
                           (string-append share "/spnavrc"))))))))
    (inputs
     (list (specification->package "libx11")
           (specification->package "libxext")
           (specification->package "libxtst")
           (specification->package "libxi")))
    (home-page "https://spacenav.sourceforge.net/")
    (synopsis "Free user-space driver for 3Dconnexion 6DOF devices")
    (description
     "Spacenavd is a free software replacement for the proprietary 3Dconnexion
driver.  Applications talk to it through libspnav over a Unix socket
(@file{/var/run/spnav.sock}).  This package is configured with
@option{--disable-x11} so the daemon does not call XOpenDisplay, which can
block under Wayland after the socket is bound.  On Linux it can also
emulate keyboard events via uinput.")
    (license license:gpl3+)))

(define-public spnavcfg
  (package
    (name "spnavcfg")
    (version "1.3")
    (source (origin
              (method url-fetch)
              (uri (string-append
                    "https://github.com/FreeSpacenav/spnavcfg/releases/download/v"
                    version "/spnavcfg-" version ".tar.gz"))
              (sha256
               (base32
                "0vb1qc4lsj6fhgzn8ynfw220q5xj3l186ldpi07hmdxr140lggar"))))
    (build-system (@ (guix build-system gnu) gnu-build-system))
    (arguments
     (list
      #:tests? #f                      ; no test suite
      #:make-flags #~(list (string-append "CC=" #$(cc-for-target)))
      #:phases
      #~(modify-phases %standard-phases
          (replace 'configure
            (lambda* (#:key inputs outputs #:allow-other-keys)
              (define (tool-dir root)
                (and root
                     (let loop ((cands (list
                                        (string-append root "/lib/qt6/libexec")
                                        (string-append root "/libexec")
                                        (string-append root "/lib/qt6")
                                        (string-append root "/bin"))))
                       (and (pair? cands)
                            (if (file-exists? (string-append (car cands) "/moc"))
                                (car cands)
                                (loop (cdr cands)))))))
              (let* ((out (assoc-ref outputs "out"))
                     (dir (or (tool-dir (assoc-ref inputs "qttools"))
                              (tool-dir (assoc-ref inputs "qtbase"))
                              (error "could not find Qt moc in qttools/qtbase"))))
                (setenv "CC" #$(cc-for-target))
                (invoke "./configure"
                        (string-append "--prefix=" out)
                        "--qt6"
                        (string-append "--qt-tooldir=" dir))))))))
    (native-inputs
     (list (specification->package "pkg-config")
           (specification->package "qttools")))
    (inputs
     (list (specification->package "libspnav")
           (specification->package "libx11")
           (specification->package "qtbase")))
    (home-page "https://spacenav.sourceforge.net/")
    (synopsis "Interactive configuration GUI for spacenavd")
    (description
     "Spnavcfg talks to a running spacenavd over the libspnav socket and lets
you adjust sensitivity, dead zones, axis inversion and button mappings without
editing the config file by hand.")
    (license license:gpl3+)))
