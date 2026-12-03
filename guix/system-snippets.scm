;;; SPDX-License-Identifier: MIT
;;; Copy-paste snippets for a Guix System operating-system.
;;;
;;; These are not a complete operating-system.  Add the services to your
;;; own config, and add spacenavd and spnavcfg as package *variables*
;;; (not as strings in specifications->packages).  Name lookup only sees
;;; official Guix packages, so a local -L module is invisible there.
;;;
;;;   guix system build -L /path/to/this-repo/guix -L /path/to/your-packages \
;;;     your-config.scm
;;;
;;; Required modules typically include:
;;;   (gnu), (guix gexp), (gnu services shepherd), (gnu services linux)
;;;   (spacemouse packages)
;;; Add your user to the "input" group so uinput and the event nodes are
;;; reachable after the udev rules land.

;; --- packages field (variables, not specifications) ---
;; (packages (append (list spacenavd spnavcfg)
;;                   (specifications->packages '("libspnav"))
;;                   %base-packages))

;; --- udev + uinput + Shepherd service ---
;;
;; (udev-rules-service (quote spacenav)
;;                     (udev-rule "70-spacenav.rules"
;;                                (string-append
;;                                 "# 3Dconnexion vendor 256f: c62e cabled puck, c62f wireless receiver, c652 Universal Receiver\n"
;;                                 "KERNEL==\"event*\", ATTRS{idVendor}==\"256f\", MODE=\"0660\", GROUP=\"input\", TAG+=\"uaccess\"\n"
;;                                 "KERNEL==\"hidraw*\", ATTRS{idVendor}==\"256f\", MODE=\"0660\", GROUP=\"input\", TAG+=\"uaccess\"\n"
;;                                 "KERNEL==\"js*\", ATTRS{idVendor}==\"256f\", MODE=\"0660\", GROUP=\"input\", TAG+=\"uaccess\"\n"
;;                                 "KERNEL==\"event*\", ATTRS{idVendor}==\"046d\", ATTRS{idProduct}==\"c626\", MODE=\"0660\", GROUP=\"input\", TAG+=\"uaccess\"\n"
;;                                 "KERNEL==\"hidraw*\", ATTRS{idVendor}==\"046d\", ATTRS{idProduct}==\"c626\", MODE=\"0660\", GROUP=\"input\", TAG+=\"uaccess\"\n"
;;                                 "KERNEL==\"uinput\", SUBSYSTEM==\"misc\", MODE=\"0660\", GROUP=\"input\", OPTIONS+=\"static_node=uinput\", TAG+=\"uaccess\"\n")))
;; (simple-service (quote uinput-module) kernel-module-loader-service-type
;;                 '("uinput"))
;;
;; ;; Writable config lives under /var/lib because /etc is in the Guix store.
;; (simple-service (quote spacenavd-state) activation-service-type
;;  (with-imported-modules '((guix build utils))
;;    #~(begin
;;        (use-modules (guix build utils))
;;        (mkdir-p "/var/lib/spacenavd")
;;        (let ((cfg "/var/lib/spacenavd/spnavrc"))
;;          (unless (file-exists? cfg)
;;            (copy-file #$(file-append spacenavd "/share/spacenavd/spnavrc")
;;                       cfg)
;;            (chmod cfg #o644))))))
;; (simple-service (quote spacenavd) shepherd-root-service-type
;;  (list (shepherd-service
;;         (provision '(spacenavd))
;;         (requirement '(udev user-processes))
;;         (documentation "Free 3Dconnexion driver daemon (spacenavd).")
;;         (start #~(make-forkexec-constructor
;;                   (list #$(file-append spacenavd "/bin/spacenavd")
;;                         "-d"
;;                         "-c" "/var/lib/spacenavd/spnavrc"
;;                         "-p" "/var/run/spnavd.pid")
;;                   #:log-file "/var/log/spacenavd.log"))
;;         (stop #~(make-kill-destructor)))))
