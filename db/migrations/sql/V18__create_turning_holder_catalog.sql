CREATE TABLE IF NOT EXISTS public.turning_holder_catalog (
    -- id: первичный ключ записи (идентификатор модели/типоразмера державки/оправки)
    id BIGSERIAL PRIMARY KEY,
    -- global_id: глобальный идентификатор записи из реестра
    global_id BIGINT NOT NULL,
    -- name: человекочитаемое наименование инструмента
    name TEXT NULL,

    -- child_type_id: идентификатор дочернего logical child-узла, используемого сервером и фронтом
    child_type_id BIGINT NULL,
    -- holder_type: доменный код или алиас типа токарного держателя/оправки
    holder_type TEXT NOT NULL,
    -- manufacturer_code: артикул/код производителя
    manufacturer_code TEXT NULL,
    -- brand_id: производитель/бренд
    --brand_id BIGINT NULL,
    -- brand_id: производитель/бренд
    brand_id TEXT NULL,

    -- mounting_type: тип базовой посадки/крепления инструмента в станке или адаптере
    mounting_type TEXT NULL,
    -- clamping_system: способ зажима пластины в гнезде державки
    clamping_system TEXT NULL,
    -- hand: исполнение по направлению
    hand TEXT NULL,
    -- coolant_through: признак подачи СОЖ через державку/оправку
    coolant_through BOOLEAN NULL,

    -- Базовая геометрия и общие технологические поля
    overall_length_mm NUMERIC(10, 3) NULL,
    overhang_length_mm NUMERIC(10, 3) NULL,
    shank_height_mm NUMERIC(10, 3) NULL,
    shank_width_mm NUMERIC(10, 3) NULL,
    shank_diameter_mm NUMERIC(10, 3) NULL,
    approach_angle_deg NUMERIC(10, 3) NULL,

    -- insert_interface_code: текстовый код совместимого гнезда/посадки под пластину
    insert_interface_code TEXT NULL,

    -- Специальная геометрия boring bars
    bar_diameter_mm NUMERIC(10, 3) NULL,
    min_bore_diameter_mm NUMERIC(10, 3) NULL,
    max_reach_mm NUMERIC(10, 3) NULL,

    -- Специальная геометрия grooving / parting holders
    cutting_width_mm NUMERIC(10, 3) NULL,
    max_cut_depth_mm NUMERIC(10, 3) NULL,
    holder_head_width_mm NUMERIC(10, 3) NULL,

    -- internal_external: применимость для наружной или внутренней обработки
    internal_external TEXT NULL,

    -- Складской учет и заметки
    qty_on_stock INTEGER NULL,
    qty_in_use INTEGER NULL,
    -- compatible_insert_total_count: количество совместимых не удаленных пластин
    -- (поддерживается триггером из миграции таблицы сопоставлений)
    compatible_insert_total_count BIGINT NULL DEFAULT 0,
    notes TEXT NULL,

    -- image_main: ID изображения (строки) в public.turning_holder_images, связанного со слотом 'image_main'
    image_main BIGINT NULL,

    -- soft delete
    is_deleted BOOLEAN NOT NULL DEFAULT false,
    deleted_at TIMESTAMPTZ NULL,

    CONSTRAINT turning_holder_catalog_qty_on_stock_nonnegative_chk
      CHECK (qty_on_stock IS NULL OR qty_on_stock >= 0),
    CONSTRAINT turning_holder_catalog_qty_in_use_nonnegative_chk
      CHECK (qty_in_use IS NULL OR qty_in_use >= 0),
    CONSTRAINT turning_holder_catalog_compatible_insert_total_count_nonnegative_chk
      CHECK (compatible_insert_total_count IS NULL OR compatible_insert_total_count >= 0),
    CONSTRAINT turning_holder_catalog_overall_length_positive_chk
      CHECK (overall_length_mm IS NULL OR overall_length_mm > 0),
    CONSTRAINT turning_holder_catalog_overhang_length_positive_chk
      CHECK (overhang_length_mm IS NULL OR overhang_length_mm > 0),
    CONSTRAINT turning_holder_catalog_shank_height_positive_chk
      CHECK (shank_height_mm IS NULL OR shank_height_mm > 0),
    CONSTRAINT turning_holder_catalog_shank_width_positive_chk
      CHECK (shank_width_mm IS NULL OR shank_width_mm > 0),
    CONSTRAINT turning_holder_catalog_shank_diameter_positive_chk
      CHECK (shank_diameter_mm IS NULL OR shank_diameter_mm > 0),
    CONSTRAINT turning_holder_catalog_approach_angle_positive_chk
      CHECK (approach_angle_deg IS NULL OR approach_angle_deg > 0),
    CONSTRAINT turning_holder_catalog_bar_diameter_positive_chk
      CHECK (bar_diameter_mm IS NULL OR bar_diameter_mm > 0),
    CONSTRAINT turning_holder_catalog_min_bore_diameter_positive_chk
      CHECK (min_bore_diameter_mm IS NULL OR min_bore_diameter_mm > 0),
    CONSTRAINT turning_holder_catalog_max_reach_positive_chk
      CHECK (max_reach_mm IS NULL OR max_reach_mm > 0),
    CONSTRAINT turning_holder_catalog_cutting_width_positive_chk
      CHECK (cutting_width_mm IS NULL OR cutting_width_mm > 0),
    CONSTRAINT turning_holder_catalog_max_cut_depth_positive_chk
      CHECK (max_cut_depth_mm IS NULL OR max_cut_depth_mm > 0),
    CONSTRAINT turning_holder_catalog_holder_head_width_positive_chk
      CHECK (holder_head_width_mm IS NULL OR holder_head_width_mm > 0),
    CONSTRAINT turning_holder_catalog_global_id_uniq UNIQUE (global_id),
    CONSTRAINT turning_holder_catalog_global_id_fk
      FOREIGN KEY (global_id)
      REFERENCES public.global_object_registry(global_id),
    CONSTRAINT turning_holder_catalog_holder_type_chk
      CHECK (
        holder_type IN (
          'external_turning_holder', 'external_turning', 'external',
          'External Turning Holders', 'external turning holders',
          'External Turning Holder', 'external turning holder',
          'Наружные', 'наружные', 'Наружный', 'наружный',
          'boring_bar', 'boring',
          'Boring Bars', 'boring bars',
          'Boring Bar', 'boring bar',
          'Расточные', 'расточные', 'Расточная', 'расточная',
          'grooving_holder', 'grooving', 'groove',
          'Grooving Holders', 'grooving holders',
          'Grooving Holder', 'grooving holder',
          'Канавочные', 'канавочные', 'Канавочный', 'канавочный', 'Канавочная', 'канавочная',
          'parting_holder', 'parting', 'cutoff', 'cut_off',
          'Parting Holders', 'parting holders',
          'Parting Holder', 'parting holder',
          'Отрезные', 'отрезные', 'Отрезной', 'отрезной', 'Отрезная', 'отрезная',
          'threading_holder', 'threading', 'thread_holder',
          'Threading Holders', 'threading holders',
          'Threading Holder', 'threading holder',
          'Резьбовые', 'резьбовые', 'Резьбовой', 'резьбовой', 'Резьбовая', 'резьбовая',
          'profiling_holder', 'profiling', 'profile',
          'Profiling Holders', 'profiling holders',
          'Profiling Holder', 'profiling holder',
          'Профильные', 'профильные', 'Профильный', 'профильный', 'Профильная', 'профильная'
        )
      ),
    CONSTRAINT turning_holder_catalog_mounting_type_chk
      CHECK (
        mounting_type IS NULL OR mounting_type IN (
          'square_shank',
          'cylindrical_shank',
          'capto',
          'vdi',
          'hsk_t',
          'modular'
        )
      ),
    CONSTRAINT turning_holder_catalog_clamping_system_chk
      CHECK (
        clamping_system IS NULL OR clamping_system IN (
          'top_clamp',
          'lever_lock',
          'screw_clamp',
          'pin_lock',
          'wedge_clamp',
          'cartridge'
        )
      ),
    CONSTRAINT turning_holder_catalog_hand_chk
      CHECK (hand IS NULL OR hand IN ('right', 'left', 'neutral')),
    CONSTRAINT turning_holder_catalog_internal_external_chk
      CHECK (internal_external IS NULL OR internal_external IN ('external', 'internal'))
);

CREATE INDEX IF NOT EXISTS idx_turning_holder_catalog_name
    ON public.turning_holder_catalog (name);

CREATE INDEX IF NOT EXISTS idx_turning_holder_catalog_name_fts
    ON public.turning_holder_catalog
    USING GIN (
      (to_tsvector('russian', coalesce(name, '')) ||
       to_tsvector('english', coalesce(name, '')))
    );

CREATE INDEX IF NOT EXISTS idx_turning_holder_catalog_child_type_id
    ON public.turning_holder_catalog (child_type_id);

CREATE INDEX IF NOT EXISTS idx_turning_holder_catalog_brand_id
    ON public.turning_holder_catalog (brand_id);

CREATE INDEX IF NOT EXISTS idx_turning_holder_catalog_holder_type
    ON public.turning_holder_catalog (holder_type);

CREATE INDEX IF NOT EXISTS idx_turning_holder_catalog_manufacturer_code
    ON public.turning_holder_catalog (manufacturer_code);

CREATE INDEX IF NOT EXISTS idx_turning_holder_catalog_mounting_type
    ON public.turning_holder_catalog (mounting_type);

CREATE INDEX IF NOT EXISTS idx_turning_holder_catalog_clamping_system
    ON public.turning_holder_catalog (clamping_system);

CREATE INDEX IF NOT EXISTS idx_turning_holder_catalog_insert_interface_code
    ON public.turning_holder_catalog (insert_interface_code);

CREATE INDEX IF NOT EXISTS idx_turning_holder_catalog_soft_delete
    ON public.turning_holder_catalog (is_deleted, deleted_at);

CREATE OR REPLACE FUNCTION public.sync_turning_holder_catalog_to_registry()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
BEGIN
  IF (TG_OP = 'INSERT') THEN
    IF (NEW.id IS NULL) THEN
      NEW.id := nextval('public.turning_holder_catalog_id_seq');
    END IF;

    IF (NEW.global_id IS NULL) THEN
      INSERT INTO public.global_object_registry (object_type, object_id)
      VALUES ('turning_holder', NEW.id)
      RETURNING global_id INTO NEW.global_id;
    ELSE
      INSERT INTO public.global_object_registry (global_id, object_type, object_id)
      VALUES (NEW.global_id, 'turning_holder', NEW.id)
      RETURNING global_id INTO NEW.global_id;
    END IF;

    RETURN NEW;
  END IF;

  IF (TG_OP = 'DELETE') THEN
    DELETE FROM public.global_object_registry
     WHERE object_type = 'turning_holder'
       AND object_id = OLD.id;
    RETURN OLD;
  END IF;

  RETURN NULL;
END;
$$;

DROP TRIGGER IF EXISTS trg_sync_turning_holder_catalog_to_registry ON public.turning_holder_catalog;
DROP TRIGGER IF EXISTS trg_sync_turning_holder_catalog_to_registry_insert ON public.turning_holder_catalog;
DROP TRIGGER IF EXISTS trg_sync_turning_holder_catalog_to_registry_delete ON public.turning_holder_catalog;

CREATE TRIGGER trg_sync_turning_holder_catalog_to_registry_insert
BEFORE INSERT ON public.turning_holder_catalog
FOR EACH ROW
EXECUTE FUNCTION public.sync_turning_holder_catalog_to_registry();

CREATE TRIGGER trg_sync_turning_holder_catalog_to_registry_delete
AFTER DELETE ON public.turning_holder_catalog
FOR EACH ROW
EXECUTE FUNCTION public.sync_turning_holder_catalog_to_registry();

CREATE TABLE IF NOT EXISTS public.turning_holder_images (
    id BIGSERIAL PRIMARY KEY,

    -- tool_id: ссылка на запись из turning_holder_catalog
    tool_id BIGINT NOT NULL REFERENCES public.turning_holder_catalog(id) ON DELETE RESTRICT,
    slot TEXT NOT NULL,

    big_bucket TEXT NULL,
    big_object_key TEXT NULL,
    big_mime_type TEXT NULL,
    big_size_bytes BIGINT NULL,

    small_bucket TEXT NULL,
    small_object_key TEXT NULL,
    small_mime_type TEXT NULL,
    small_size_bytes BIGINT NULL,

    is_deleted BOOLEAN NOT NULL DEFAULT false,
    deleted_at TIMESTAMPTZ NULL,

    created_at TIMESTAMPTZ NOT NULL DEFAULT now(),
    updated_at TIMESTAMPTZ NOT NULL DEFAULT now(),

    CONSTRAINT turning_holder_images_slot_allowed_chk
      CHECK (slot IN ('image_main'))
);

CREATE UNIQUE INDEX IF NOT EXISTS ux_turning_holder_images_tool_slot_active
    ON public.turning_holder_images (tool_id, slot)
    WHERE is_deleted = false;

ALTER TABLE public.turning_holder_catalog
  DROP CONSTRAINT IF EXISTS turning_holder_catalog_image_main_fk;

ALTER TABLE public.turning_holder_catalog
  ADD CONSTRAINT turning_holder_catalog_image_main_fk
  FOREIGN KEY (image_main)
  REFERENCES public.turning_holder_images(id)
  ON DELETE SET NULL;

CREATE INDEX IF NOT EXISTS idx_turning_holder_images_tool_id
    ON public.turning_holder_images (tool_id);

CREATE INDEX IF NOT EXISTS idx_turning_holder_images_tool_id_slot
    ON public.turning_holder_images (tool_id, slot);

CREATE INDEX IF NOT EXISTS idx_turning_holder_images_soft_delete
    ON public.turning_holder_images (is_deleted, deleted_at);

CREATE OR REPLACE FUNCTION public.sync_turning_holder_images_to_catalog()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
BEGIN
  IF (TG_OP = 'INSERT') THEN
    IF (NEW.is_deleted = false) THEN
      EXECUTE format('UPDATE public.turning_holder_catalog SET %I = $1 WHERE id = $2', NEW.slot)
        USING NEW.id, NEW.tool_id;
    END IF;
    RETURN NEW;
  END IF;

  IF (TG_OP = 'UPDATE') THEN
    IF (NEW.tool_id <> OLD.tool_id) OR (NEW.slot <> OLD.slot) OR (NEW.is_deleted <> OLD.is_deleted) THEN
      EXECUTE format('UPDATE public.turning_holder_catalog SET %I = NULL WHERE id = $1 AND %I = $2', OLD.slot, OLD.slot)
        USING OLD.tool_id, OLD.id;
    END IF;

    IF (NEW.is_deleted = false) THEN
      EXECUTE format('UPDATE public.turning_holder_catalog SET %I = $1 WHERE id = $2', NEW.slot)
        USING NEW.id, NEW.tool_id;
    END IF;

    RETURN NEW;
  END IF;

  IF (TG_OP = 'DELETE') THEN
    EXECUTE format('UPDATE public.turning_holder_catalog SET %I = NULL WHERE id = $1 AND %I = $2', OLD.slot, OLD.slot)
      USING OLD.tool_id, OLD.id;
    RETURN OLD;
  END IF;

  RETURN NULL;
END;
$$;

DROP TRIGGER IF EXISTS trg_sync_turning_holder_images_to_catalog ON public.turning_holder_images;

CREATE TRIGGER trg_sync_turning_holder_images_to_catalog
AFTER INSERT OR UPDATE OR DELETE ON public.turning_holder_images
FOR EACH ROW
EXECUTE FUNCTION public.sync_turning_holder_images_to_catalog();

CREATE OR REPLACE FUNCTION public.prevent_restore_when_parent_deleted_turning_holder_images()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
BEGIN
  IF NEW.is_deleted = false AND (OLD.is_deleted = true OR OLD.deleted_at IS NOT NULL) THEN
    IF EXISTS (
      SELECT 1 FROM public.turning_holder_catalog t
      WHERE t.id = NEW.tool_id AND t.is_deleted = true
    ) THEN
      RAISE EXCEPTION 'Cannot restore turning_holder_images: parent turning_holder_catalog(id=%) is soft-deleted. Restore parent first.', NEW.tool_id;
    END IF;
  END IF;
  RETURN NEW;
END;
$$;

DROP TRIGGER IF EXISTS trg_prevent_restore_turning_holder_images ON public.turning_holder_images;

CREATE TRIGGER trg_prevent_restore_turning_holder_images
BEFORE UPDATE OF is_deleted, deleted_at ON public.turning_holder_images
FOR EACH ROW
EXECUTE FUNCTION public.prevent_restore_when_parent_deleted_turning_holder_images();

CREATE OR REPLACE FUNCTION public.cascade_soft_delete_from_turning_holder_catalog()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
BEGIN
  IF (NEW.is_deleted IS NOT DISTINCT FROM OLD.is_deleted)
     AND (NEW.deleted_at IS NOT DISTINCT FROM OLD.deleted_at) THEN
    RETURN NEW;
  END IF;

  IF NEW.is_deleted = true THEN
    UPDATE public.turning_holder_images i
       SET is_deleted = true,
           deleted_at = now()
     WHERE i.tool_id = NEW.id
       AND (i.is_deleted IS DISTINCT FROM true OR i.deleted_at IS NULL);
  ELSE
    UPDATE public.turning_holder_images i
       SET is_deleted = false,
           deleted_at = NULL
     WHERE i.tool_id = NEW.id
       AND (i.is_deleted IS DISTINCT FROM false OR i.deleted_at IS NOT NULL);
  END IF;

  RETURN NEW;
END;
$$;

DROP TRIGGER IF EXISTS trg_cascade_soft_delete_from_turning_holder_catalog ON public.turning_holder_catalog;

CREATE TRIGGER trg_cascade_soft_delete_from_turning_holder_catalog
AFTER UPDATE OF is_deleted, deleted_at ON public.turning_holder_catalog
FOR EACH ROW
EXECUTE FUNCTION public.cascade_soft_delete_from_turning_holder_catalog();
