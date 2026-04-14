CREATE TABLE IF NOT EXISTS public.special_milling_tool_catalog (
    -- id: первичный ключ записи (идентификатор модели/типоразмера специальной фрезы)
    id BIGSERIAL PRIMARY KEY,
    -- global_id: глобальный идентификатор записи из реестра
    global_id BIGINT NOT NULL,
    -- name: человекочитаемое наименование инструмента
    name TEXT NULL,
    -- cutting_materials: канонический список обрабатываемых материалов через запятую
    cutting_materials TEXT NULL,

    -- child_type_id: идентификатор дочернего узла/подтипа, используемого сервером и фронтом
    child_type_id BIGINT NULL,
    -- cutter_type: доменный код или алиас специальной фрезы
    cutter_type TEXT NOT NULL,
    -- tool_construction: конструкция фрезы
    tool_construction TEXT NOT NULL,
    -- brand_id: производитель/бренд
    brand_id TEXT NULL,
    -- shank_type_id: тип хвостовика для инструмента с хвостовиком
    --shank_type_id BIGINT NULL,
    -- mounting_type: общий способ крепления/посадки инструмента
    mounting_type TEXT NULL,
    -- coolant_through: признак подачи СОЖ через инструмент
    coolant_through BOOLEAN NULL,

    -- Базовая геометрия и общие технологические поля
    shank_diameter_mm NUMERIC(10, 3) NULL,
    overall_length_mm NUMERIC(10, 3) NULL,
    cutting_diameter_mm NUMERIC(10, 3) NULL,
    flute_length_mm NUMERIC(10, 3) NULL,
    corner_radius_mm NUMERIC(10, 3) NULL DEFAULT 0,
    taper_angle_deg NUMERIC(10, 3) NULL,
    teeth_count INTEGER NULL,
    max_ramp_angle_deg NUMERIC(10, 3) NULL,
    helix_angle_deg NUMERIC(10, 3) NULL,

    -- Специальная геометрия: общая ширина/толщина реза
    cutting_width_mm NUMERIC(10, 3) NULL,

    -- Дисковые фрезы
    arbor_hole_diameter_mm NUMERIC(10, 3) NULL,
    hub_diameter_mm NUMERIC(10, 3) NULL,

    -- Бочковые фрезы
    barrel_radius_mm NUMERIC(10, 3) NULL,
    effective_radius_mm NUMERIC(10, 3) NULL,
    profile_height_mm NUMERIC(10, 3) NULL,
    contact_width_mm NUMERIC(10, 3) NULL,

    -- Грибковые / T-slot / Woodruff / Lollipop
    head_diameter_mm NUMERIC(10, 3) NULL,
    neck_diameter_mm NUMERIC(10, 3) NULL,
    neck_length_mm NUMERIC(10, 3) NULL,
    reach_length_mm NUMERIC(10, 3) NULL,
    undercut_depth_mm NUMERIC(10, 3) NULL,

    -- Складской учет и заметки
    qty_on_stock INTEGER NULL,
    qty_in_use INTEGER NULL,
    -- compatible_insert_total_count: количество совместимых не удаленных пластин
    -- (поддерживается триггером из миграции таблицы сопоставлений)
    compatible_insert_total_count BIGINT NULL DEFAULT 0,
    notes TEXT NULL,

    -- image_main: ID изображения (строки) в public.special_milling_tool_images, связанного со слотом 'image_main'
    image_main BIGINT NULL,

    -- tool_material: материал инструмента/корпуса
    tool_material TEXT NULL,
    -- rotation_direction: направление вращения/резания
    rotation_direction TEXT NULL,

    -- soft delete
    is_deleted BOOLEAN NOT NULL DEFAULT false,
    deleted_at TIMESTAMPTZ NULL,

    CONSTRAINT special_milling_tool_catalog_qty_on_stock_nonnegative_chk
      CHECK (qty_on_stock IS NULL OR qty_on_stock >= 0),
    CONSTRAINT special_milling_tool_catalog_qty_in_use_nonnegative_chk
      CHECK (qty_in_use IS NULL OR qty_in_use >= 0),
    CONSTRAINT special_milling_tool_catalog_compatible_insert_total_count_nonnegative_chk
      CHECK (compatible_insert_total_count IS NULL OR compatible_insert_total_count >= 0),
    CONSTRAINT special_milling_tool_catalog_teeth_count_positive_chk
      CHECK (teeth_count IS NULL OR teeth_count > 0),
    CONSTRAINT special_milling_tool_catalog_corner_radius_nonnegative_chk
      CHECK (corner_radius_mm IS NULL OR corner_radius_mm >= 0),
    CONSTRAINT special_milling_tool_catalog_shank_diameter_positive_chk
      CHECK (shank_diameter_mm IS NULL OR shank_diameter_mm > 0),
    CONSTRAINT special_milling_tool_catalog_overall_length_positive_chk
      CHECK (overall_length_mm IS NULL OR overall_length_mm > 0),
    CONSTRAINT special_milling_tool_catalog_cutting_diameter_positive_chk
      CHECK (cutting_diameter_mm IS NULL OR cutting_diameter_mm > 0),
    CONSTRAINT special_milling_tool_catalog_flute_length_positive_chk
      CHECK (flute_length_mm IS NULL OR flute_length_mm > 0),
    CONSTRAINT special_milling_tool_catalog_taper_angle_positive_chk
      CHECK (taper_angle_deg IS NULL OR taper_angle_deg > 0),
    CONSTRAINT special_milling_tool_catalog_max_ramp_angle_positive_chk
      CHECK (max_ramp_angle_deg IS NULL OR max_ramp_angle_deg > 0),
    CONSTRAINT special_milling_tool_catalog_helix_angle_positive_chk
      CHECK (helix_angle_deg IS NULL OR helix_angle_deg > 0),
    CONSTRAINT special_milling_tool_catalog_cutting_width_positive_chk
      CHECK (cutting_width_mm IS NULL OR cutting_width_mm > 0),
    CONSTRAINT special_milling_tool_catalog_arbor_hole_diameter_positive_chk
      CHECK (arbor_hole_diameter_mm IS NULL OR arbor_hole_diameter_mm > 0),
    CONSTRAINT special_milling_tool_catalog_hub_diameter_positive_chk
      CHECK (hub_diameter_mm IS NULL OR hub_diameter_mm > 0),
    CONSTRAINT special_milling_tool_catalog_barrel_radius_positive_chk
      CHECK (barrel_radius_mm IS NULL OR barrel_radius_mm > 0),
    CONSTRAINT special_milling_tool_catalog_effective_radius_positive_chk
      CHECK (effective_radius_mm IS NULL OR effective_radius_mm > 0),
    CONSTRAINT special_milling_tool_catalog_profile_height_positive_chk
      CHECK (profile_height_mm IS NULL OR profile_height_mm > 0),
    CONSTRAINT special_milling_tool_catalog_contact_width_positive_chk
      CHECK (contact_width_mm IS NULL OR contact_width_mm > 0),
    CONSTRAINT special_milling_tool_catalog_head_diameter_positive_chk
      CHECK (head_diameter_mm IS NULL OR head_diameter_mm > 0),
    CONSTRAINT special_milling_tool_catalog_neck_diameter_positive_chk
      CHECK (neck_diameter_mm IS NULL OR neck_diameter_mm > 0),
    CONSTRAINT special_milling_tool_catalog_neck_length_positive_chk
      CHECK (neck_length_mm IS NULL OR neck_length_mm > 0),
    CONSTRAINT special_milling_tool_catalog_reach_length_positive_chk
      CHECK (reach_length_mm IS NULL OR reach_length_mm > 0),
    CONSTRAINT special_milling_tool_catalog_undercut_depth_positive_chk
      CHECK (undercut_depth_mm IS NULL OR undercut_depth_mm > 0),
    CONSTRAINT special_milling_tool_catalog_global_id_uniq UNIQUE (global_id),
    CONSTRAINT special_milling_tool_catalog_global_id_fk
      FOREIGN KEY (global_id)
      REFERENCES public.global_object_registry(global_id),
    CONSTRAINT special_milling_tool_catalog_cutter_type_chk
      CHECK (
        cutter_type IN (
          'disc_mill', 'Дисковые', 'дисковые', 'Дисковая', 'дисковая',
          'barrel_mill', 'Бочковые', 'бочковые', 'Бочковая', 'бочковая',
          'mushroom_mill', 'Грибковые', 'грибковые', 'Грибковая', 'грибковая',
          't_slot_mill', 't-slot', 'Т-пазовые', 'т-пазовые', 'Т-пазовая', 'т-пазовая',
          'woodruff_mill', 'woodruff', 'Шпоночные', 'шпоночные', 'Шпоночная', 'шпоночная',
          'lollipop_mill', 'lollipop', 'Леденцовые', 'леденцовые', 'Леденцовая', 'леденцовая'
        )
      ),
    CONSTRAINT special_milling_tool_catalog_tool_construction_chk
      CHECK (tool_construction IN ('solid', 'indexable')),
    CONSTRAINT special_milling_tool_catalog_mounting_type_chk
      CHECK (mounting_type IS NULL OR mounting_type IN ('shank', 'arbor', 'shell_mill_arbor', 'modular')),
    CONSTRAINT special_milling_tool_catalog_rotation_direction_chk
      CHECK (rotation_direction IS NULL OR rotation_direction IN ('right', 'left', 'neutral'))
);

CREATE INDEX IF NOT EXISTS idx_special_milling_tool_catalog_name
    ON public.special_milling_tool_catalog (name);

CREATE INDEX IF NOT EXISTS idx_special_milling_tool_catalog_cutting_materials
    ON public.special_milling_tool_catalog (cutting_materials);

CREATE INDEX IF NOT EXISTS idx_special_milling_tool_catalog_name_fts
    ON public.special_milling_tool_catalog
    USING GIN (
      (to_tsvector('russian', coalesce(name, '')) ||
       to_tsvector('english', coalesce(name, '')))
    );

CREATE INDEX IF NOT EXISTS idx_special_milling_tool_catalog_child_type_id
    ON public.special_milling_tool_catalog (child_type_id);

CREATE INDEX IF NOT EXISTS idx_special_milling_tool_catalog_brand_id
    ON public.special_milling_tool_catalog (brand_id);

CREATE INDEX IF NOT EXISTS idx_special_milling_tool_catalog_cutter_type
    ON public.special_milling_tool_catalog (cutter_type);

CREATE INDEX IF NOT EXISTS idx_special_milling_tool_catalog_mounting_type
    ON public.special_milling_tool_catalog (mounting_type);

CREATE INDEX IF NOT EXISTS idx_special_milling_tool_catalog_soft_delete
    ON public.special_milling_tool_catalog (is_deleted, deleted_at);

CREATE OR REPLACE FUNCTION public.sync_special_milling_tool_catalog_to_registry()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
BEGIN
  IF (TG_OP = 'INSERT') THEN
    IF (NEW.id IS NULL) THEN
      NEW.id := nextval('public.special_milling_tool_catalog_id_seq');
    END IF;

    IF (NEW.global_id IS NULL) THEN
      INSERT INTO public.global_object_registry (object_type, object_id)
      VALUES ('special_milling_tool', NEW.id)
      RETURNING global_id INTO NEW.global_id;
    ELSE
      INSERT INTO public.global_object_registry (global_id, object_type, object_id)
      VALUES (NEW.global_id, 'special_milling_tool', NEW.id)
      RETURNING global_id INTO NEW.global_id;
    END IF;

    RETURN NEW;
  END IF;

  IF (TG_OP = 'DELETE') THEN
    DELETE FROM public.global_object_registry
     WHERE object_type = 'special_milling_tool'
       AND object_id = OLD.id;
    RETURN OLD;
  END IF;

  RETURN NULL;
END;
$$;

DROP TRIGGER IF EXISTS trg_sync_special_milling_tool_catalog_to_registry ON public.special_milling_tool_catalog;
DROP TRIGGER IF EXISTS trg_sync_special_milling_tool_catalog_to_registry_insert ON public.special_milling_tool_catalog;
DROP TRIGGER IF EXISTS trg_sync_special_milling_tool_catalog_to_registry_delete ON public.special_milling_tool_catalog;

CREATE TRIGGER trg_sync_special_milling_tool_catalog_to_registry_insert
BEFORE INSERT ON public.special_milling_tool_catalog
FOR EACH ROW
EXECUTE FUNCTION public.sync_special_milling_tool_catalog_to_registry();

CREATE TRIGGER trg_sync_special_milling_tool_catalog_to_registry_delete
AFTER DELETE ON public.special_milling_tool_catalog
FOR EACH ROW
EXECUTE FUNCTION public.sync_special_milling_tool_catalog_to_registry();

CREATE TABLE IF NOT EXISTS public.special_milling_tool_images (
    -- id: первичный ключ изображения
    id BIGSERIAL PRIMARY KEY,

    -- tool_id: ссылка на инструмент (1 инструмент -> N изображений по слотам)
    tool_id BIGINT NOT NULL REFERENCES public.special_milling_tool_catalog(id) ON DELETE RESTRICT,

    -- slot: имя колонки в special_milling_tool_catalog, к которой относится изображение
    slot TEXT NOT NULL,

    -- big: большое изображение (оригинал)
    big_bucket TEXT NULL,
    big_object_key TEXT NULL,
    big_mime_type TEXT NULL,
    big_size_bytes BIGINT NULL,

    -- small: маленькое изображение (превью, копия большого)
    small_bucket TEXT NULL,
    small_object_key TEXT NULL,
    small_mime_type TEXT NULL,
    small_size_bytes BIGINT NULL,

    -- soft delete
    is_deleted BOOLEAN NOT NULL DEFAULT false,
    deleted_at TIMESTAMPTZ NULL,

    -- временные метки
    created_at TIMESTAMPTZ NOT NULL DEFAULT now(),
    updated_at TIMESTAMPTZ NOT NULL DEFAULT now(),

    CONSTRAINT special_milling_tool_images_slot_allowed_chk
      CHECK (slot IN ('image_main'))
);

CREATE UNIQUE INDEX IF NOT EXISTS ux_special_milling_tool_images_tool_slot_active
    ON public.special_milling_tool_images (tool_id, slot)
    WHERE is_deleted = false;

ALTER TABLE public.special_milling_tool_catalog
  DROP CONSTRAINT IF EXISTS special_milling_tool_catalog_image_main_fk;

ALTER TABLE public.special_milling_tool_catalog
  ADD CONSTRAINT special_milling_tool_catalog_image_main_fk
  FOREIGN KEY (image_main)
  REFERENCES public.special_milling_tool_images(id)
  ON DELETE SET NULL;

CREATE INDEX IF NOT EXISTS idx_special_milling_tool_images_tool_id
    ON public.special_milling_tool_images (tool_id);

CREATE INDEX IF NOT EXISTS idx_special_milling_tool_images_tool_id_slot
    ON public.special_milling_tool_images (tool_id, slot);

CREATE INDEX IF NOT EXISTS idx_special_milling_tool_images_soft_delete
    ON public.special_milling_tool_images (is_deleted, deleted_at);

CREATE OR REPLACE FUNCTION public.sync_special_milling_tool_images_to_catalog()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
BEGIN
  IF (TG_OP = 'INSERT') THEN
    IF (NEW.is_deleted = false) THEN
      EXECUTE format('UPDATE public.special_milling_tool_catalog SET %I = $1 WHERE id = $2', NEW.slot)
        USING NEW.id, NEW.tool_id;
    END IF;
    RETURN NEW;
  END IF;

  IF (TG_OP = 'UPDATE') THEN
    IF (NEW.tool_id <> OLD.tool_id) OR (NEW.slot <> OLD.slot) OR (NEW.is_deleted <> OLD.is_deleted) THEN
      EXECUTE format('UPDATE public.special_milling_tool_catalog SET %I = NULL WHERE id = $1 AND %I = $2', OLD.slot, OLD.slot)
        USING OLD.tool_id, OLD.id;
    END IF;

    IF (NEW.is_deleted = false) THEN
      EXECUTE format('UPDATE public.special_milling_tool_catalog SET %I = $1 WHERE id = $2', NEW.slot)
        USING NEW.id, NEW.tool_id;
    END IF;

    RETURN NEW;
  END IF;

  IF (TG_OP = 'DELETE') THEN
    EXECUTE format('UPDATE public.special_milling_tool_catalog SET %I = NULL WHERE id = $1 AND %I = $2', OLD.slot, OLD.slot)
      USING OLD.tool_id, OLD.id;
    RETURN OLD;
  END IF;

  RETURN NULL;
END;
$$;

DROP TRIGGER IF EXISTS trg_sync_special_milling_tool_images_to_catalog ON public.special_milling_tool_images;

CREATE TRIGGER trg_sync_special_milling_tool_images_to_catalog
AFTER INSERT OR UPDATE OR DELETE ON public.special_milling_tool_images
FOR EACH ROW
EXECUTE FUNCTION public.sync_special_milling_tool_images_to_catalog();

CREATE OR REPLACE FUNCTION public.prevent_restore_when_parent_deleted_special_milling_tool_images()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
BEGIN
  IF NEW.is_deleted = false AND (OLD.is_deleted = true OR OLD.deleted_at IS NOT NULL) THEN
    IF EXISTS (
      SELECT 1 FROM public.special_milling_tool_catalog t
      WHERE t.id = NEW.tool_id AND t.is_deleted = true
    ) THEN
      RAISE EXCEPTION 'Cannot restore special_milling_tool_images: parent special_milling_tool_catalog(id=%) is soft-deleted. Restore parent first.', NEW.tool_id;
    END IF;
  END IF;
  RETURN NEW;
END;
$$;

DROP TRIGGER IF EXISTS trg_prevent_restore_special_milling_tool_images ON public.special_milling_tool_images;

CREATE TRIGGER trg_prevent_restore_special_milling_tool_images
BEFORE UPDATE OF is_deleted, deleted_at ON public.special_milling_tool_images
FOR EACH ROW
EXECUTE FUNCTION public.prevent_restore_when_parent_deleted_special_milling_tool_images();

-- Trigger function: cascade_soft_delete_from_special_milling_tool_catalog
-- Что делает:
-- - AFTER UPDATE OF is_deleted, deleted_at на special_milling_tool_catalog
--   каскадирует soft-delete/restore в special_milling_tool_images.
-- - При soft-delete детям ставит is_deleted=true, deleted_at=now().
-- - При restore детям ставит is_deleted=false, deleted_at=NULL.
CREATE OR REPLACE FUNCTION public.cascade_soft_delete_from_special_milling_tool_catalog()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
BEGIN
  IF (NEW.is_deleted IS NOT DISTINCT FROM OLD.is_deleted)
     AND (NEW.deleted_at IS NOT DISTINCT FROM OLD.deleted_at) THEN
    RETURN NEW;
  END IF;

  IF NEW.is_deleted = true THEN
    UPDATE public.special_milling_tool_images i
       SET is_deleted = true,
           deleted_at = now()
     WHERE i.tool_id = NEW.id
       AND (i.is_deleted IS DISTINCT FROM true OR i.deleted_at IS NULL);
  ELSE
    UPDATE public.special_milling_tool_images i
       SET is_deleted = false,
           deleted_at = NULL
     WHERE i.tool_id = NEW.id
       AND (i.is_deleted IS DISTINCT FROM false OR i.deleted_at IS NOT NULL);
  END IF;

  RETURN NEW;
END;
$$;

DROP TRIGGER IF EXISTS trg_cascade_soft_delete_from_special_milling_tool_catalog ON public.special_milling_tool_catalog;

CREATE TRIGGER trg_cascade_soft_delete_from_special_milling_tool_catalog
AFTER UPDATE OF is_deleted, deleted_at ON public.special_milling_tool_catalog
FOR EACH ROW
EXECUTE FUNCTION public.cascade_soft_delete_from_special_milling_tool_catalog();

DROP TRIGGER IF EXISTS trg_refresh_oib_owner_from_smtool
  ON public.special_milling_tool_catalog;

CREATE TRIGGER trg_refresh_oib_owner_from_smtool
AFTER UPDATE OF name ON public.special_milling_tool_catalog
FOR EACH ROW
EXECUTE FUNCTION public.refresh_oib_owner_fields_from_catalog('special_milling_tool');

DROP TRIGGER IF EXISTS trg_cascade_oib_from_smtool
  ON public.special_milling_tool_catalog;

CREATE TRIGGER trg_cascade_oib_from_smtool
AFTER UPDATE OF is_deleted, deleted_at ON public.special_milling_tool_catalog
FOR EACH ROW
EXECUTE FUNCTION public.cascade_soft_delete_from_owner_to_oib();
