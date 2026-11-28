################################################################################
#
# lane-det
#
################################################################################

LANE_DET_SITE = $(TOPDIR)/package/lane-det
LANE_DET_SITE_METHOD = local
LANE_DET_DEPENDENCIES = display host-pkgconf opencv4 vvcam

ifeq ($(BR2_PACKAGE_LANE_DET_QT),y)
LANE_DET_DEPENDENCIES += qt5base
LANE_DET_CONF_OPTS += -DLANE_DET_QT=ON
endif

$(eval $(cmake-package))
